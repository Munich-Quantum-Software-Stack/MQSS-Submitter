/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The multicore test device library: Parent Device "mc" with Child Devices
// "mc-core-0" and "mc-core-1", device prefix MC. Built once per Spec Version,
// plus a v1.3.3 variant without the re-attachment symbol.
//
// This build has no prefixed QDMI headers, so the MC_QDMI_device_* functions
// are defined by hand with the signatures of the plain qdmi/device.h. Like
// InstrumentedDriver.cpp, this file uses no std::ranges algorithms and no
// inline variables: either creates STB_GNU_UNIQUE symbols, which keep the
// module from ever unloading.

#include "fixtures/MulticoreDeviceControl.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <qdmi/device.h>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct QDMI_Child_Device_impl_d {
  int core;
};

struct QDMI_Device_Session_impl_d {
  int id = 0;
  int core = kMulticoreTargetParent;
  bool initialized = false;
  bool freed = false;
  std::map<int, std::string> parameters;
};

struct QDMI_Device_Job_impl_d {
  int id = 0;        // handle number, from 1 after each reset
  std::string jobId; // ID property; a retrieved handle shares its original's
  QDMI_Device_Session_impl_d *session = nullptr;
  bool retrieved = false;
  bool freed = false;
  std::optional<int> format;
  std::optional<std::string> program;                // a non-batch program
  std::optional<std::vector<QDMI_Device_Job>> batch; // the accepted list
  // Every member of every list this Job ever accepted. A device may keep using
  // them until this Job is freed, even after its list is replaced or its format
  // changes.
  std::vector<QDMI_Device_Job> everListed;
  std::size_t shots = 1;
  QDMI_Job_Status status = QDMI_JOB_STATUS_CREATED;
};

namespace {

constexpr int CoreCount = 2;
// Initialize, finalize, and session alloc have no core: only
// kMulticoreTargetAny matches them.
constexpr int NoCore = -3;

struct Injection {
  int op;
  int detail;
  int target;
  int nth;
  int status;
  int seen = 0;
};

struct AcceptedBatch {
  int owner;
  std::vector<int> members;
};

struct FixtureState {
  std::array<QDMI_Child_Device_impl_d, CoreCount> cores{{{0}, {1}}};
  std::vector<Injection> injections;
  std::string libraryVersion{MQSS_MULTICORE_SPEC_VERSION,
                             sizeof(MQSS_MULTICORE_SPEC_VERSION)};
  int childDevicesMode = MC_CHILDREN_NORMAL;
  std::vector<std::string> events;
  // Every session since reset, by id - 1. Freed sessions stay for readback.
  std::vector<std::unique_ptr<QDMI_Device_Session_impl_d>> sessions;
  std::size_t liveSessions = 0;
  // Every device Job since reset, by id - 1. Freed ones stay for readback.
  std::vector<std::unique_ptr<QDMI_Device_Job_impl_d>> jobs;
  std::size_t liveJobs = 0;
  bool throwOnJobFree = false;
  bool batchOnly = false;
  bool acceptEmptyBatch = false;
  bool holdBatches = false;
  bool parentBatchOnly = false;
  bool failBatches = false;
  std::vector<AcceptedBatch> batches;
};

FixtureState &state() {
  static FixtureState fixture;
  return fixture;
}

void record(std::string event) { state().events.push_back(std::move(event)); }

// The status injected for this call, if an injection matches it.
std::optional<int> injected(int op, int detail, int core) {
  std::optional<int> status;
  for (Injection &injection : state().injections) {
    const bool matches =
        injection.op == op &&
        (injection.detail == kMulticoreAnyDetail ||
         injection.detail == detail) &&
        (injection.target == kMulticoreTargetAny || injection.target == core);
    if (matches && ++injection.seen == injection.nth) {
      status = injection.status;
    }
  }
  return status;
}

// Answers a query under QDMI's rules: a null value returns only the size, and
// a buffer that is too small is an invalid argument.
int answer(const void *data, std::size_t bytes, std::size_t size, void *value,
           std::size_t *sizeRet) {
  if (value != nullptr) {
    if (size < bytes) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    if (bytes > 0) {
      std::memcpy(value, data, bytes);
    }
  }
  if (sizeRet != nullptr) {
    *sizeRet = bytes;
  }
  return QDMI_SUCCESS;
}

std::string nameOf(int core) {
  return core == kMulticoreTargetParent ? "mc"
                                        : "mc-core-" + std::to_string(core);
}

int answerChildDevices(const QDMI_Device_Session_impl_d &session,
                       std::size_t size, void *value, std::size_t *sizeRet) {
  FixtureState &fixture = state();
  if (session.core != kMulticoreTargetParent ||
      fixture.childDevicesMode == MC_CHILDREN_NOT_SUPPORTED) {
    return QDMI_ERROR_NOTSUPPORTED;
  }
  std::array<QDMI_Child_Device, CoreCount> list{&fixture.cores[0],
                                                &fixture.cores[1]};
  std::size_t bytes = sizeof(list);
  switch (fixture.childDevicesMode) {
  case MC_CHILDREN_EMPTY:
    bytes = 0;
    break;
  case MC_CHILDREN_BAD_SIZE:
    bytes = sizeof(list) + 1;
    break;
  case MC_CHILDREN_NULL_HANDLE:
    list[1] = nullptr;
    break;
  case MC_CHILDREN_REPEATED_HANDLE:
    list[1] = list[0];
    break;
  case MC_CHILDREN_HUGE_SIZE:
    bytes = std::numeric_limits<std::size_t>::max() /
            sizeof(QDMI_Child_Device) * sizeof(QDMI_Child_Device);
    break;
  default:
    break;
  }
  if (value != nullptr) {
    if (size < bytes) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    std::memcpy(value, list.data(), std::min(bytes, sizeof(list)));
    if (fixture.childDevicesMode == MC_CHILDREN_SIZE_CHANGES) {
      bytes = sizeof(QDMI_Child_Device);
    }
  }
  if (sizeRet != nullptr) {
    *sizeRet = bytes;
  }
  return QDMI_SUCCESS;
}

bool isStringParameter(int param) {
  return param == QDMI_DEVICE_SESSION_PARAMETER_TOKEN ||
         param == QDMI_DEVICE_SESSION_PARAMETER_BASEURL ||
         (param >= QDMI_DEVICE_SESSION_PARAMETER_CUSTOM1 &&
          param <= QDMI_DEVICE_SESSION_PARAMETER_CUSTOM5);
}

// The core a CHILDDEVICE value selects, or nullopt for an unknown handle. The
// value is the QDMI_Child_Device handle itself, not a pointer to it.
std::optional<int> coreOf(const void *value) {
  const auto *child = static_cast<const QDMI_Child_Device_impl_d *>(value);
  for (const auto &core : state().cores) {
    if (child == &core) {
      return core.core;
    }
  }
  return std::nullopt;
}

bool knownJob(QDMI_Device_Job job) {
  for (const auto &owned : state().jobs) {
    if (owned.get() == job) {
      return true;
    }
  }
  return false;
}

// A Job the caller may use: known and not freed. A freed one is recorded, so
// tests can assert the Driver never uses a device Job after freeing it.
bool usable(QDMI_Device_Job job) {
  if (job == nullptr || !knownJob(job)) {
    return false;
  }
  if (job->freed) {
    record("use_after_free " + std::to_string(job->id));
    return false;
  }
  return true;
}

// Whether a batch Job that is not freed holds `job` in its accepted list.
bool inLiveBatch(QDMI_Device_Job job) {
  for (const auto &owned : state().jobs) {
    if (!owned->freed && owned->batch &&
        std::find(owned->batch->begin(), owned->batch->end(), job) !=
            owned->batch->end()) {
      return true;
    }
  }
  return false;
}

// Whether a Job that is not freed has ever accepted a list holding `job`:
// the full lifetime contract, which only freeing the holder ends. inLiveBatch,
// above, is the narrower "in the current list" that cancel uses.
bool listedByLiveHolder(QDMI_Device_Job job) {
  for (const auto &owned : state().jobs) {
    if (!owned->freed &&
        (std::find(owned->everListed.begin(), owned->everListed.end(), job) !=
             owned->everListed.end() ||
         (owned->batch && std::find(owned->batch->begin(), owned->batch->end(),
                                    job) != owned->batch->end()))) {
      return true;
    }
  }
  return false;
}

// The configured device a session belongs to: the Driver passes each config
// line's BASEURL to its sessions, so two lines of this library differ here.
std::string baseUrlOf(const QDMI_Device_Session_impl_d &session) {
  const auto found =
      session.parameters.find(QDMI_DEVICE_SESSION_PARAMETER_BASEURL);
  return found != session.parameters.end() ? found->second : std::string{};
}

QDMI_Device_Job newJob(QDMI_Device_Session_impl_d *session) {
  FixtureState &fixture = state();
  auto created = std::make_unique<QDMI_Device_Job_impl_d>();
  created->id = static_cast<int>(fixture.jobs.size()) + 1;
  created->jobId = std::to_string(created->id);
  created->session = session;
  fixture.jobs.push_back(std::move(created));
  ++fixture.liveJobs;
  return fixture.jobs.back().get();
}

// A held batch finishes once the hold is lifted.
void settle(QDMI_Device_Job_impl_d &job) {
  if (job.status == QDMI_JOB_STATUS_RUNNING && !state().holdBatches) {
    job.status = QDMI_JOB_STATUS_DONE;
  }
}

bool isJobParameter(int param) {
  return (param >= 0 && param < QDMI_DEVICE_JOB_PARAMETER_MAX) ||
         (param >= QDMI_DEVICE_JOB_PARAMETER_CUSTOM1 &&
          param <= QDMI_DEVICE_JOB_PARAMETER_CUSTOM5);
}

int setJobProgram(QDMI_Device_Job job, std::size_t size, const void *value) {
  FixtureState &fixture = state();
  const bool batch = job->format == QDMI_PROGRAM_FORMAT_BATCHJOB;
  if (size == 0 && !(batch && fixture.acceptEmptyBatch)) {
    return QDMI_ERROR_INVALIDARGUMENT; // device.h: an empty program
  }
  if (!batch) {
    job->program = std::string(static_cast<const char *>(value), size);
    return QDMI_SUCCESS;
  }
  if (size % sizeof(QDMI_Device_Job) != 0) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  std::vector<QDMI_Device_Job> members(size / sizeof(QDMI_Device_Job));
  if (size > 0) {
    std::memcpy(static_cast<void *>(members.data()), value, size);
  }
  AcceptedBatch accepted{.owner = job->id, .members = {}};
  for (QDMI_Device_Job member : members) {
    if (member == job || !usable(member)) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    accepted.members.push_back(member->id);
  }
  // One by one: a range insert pulls in std::ranges::iter_move (see the
  // top of this file).
  for (QDMI_Device_Job member : members) {
    job->everListed.push_back(member);
  }
  job->batch = std::move(members);
  fixture.batches.push_back(std::move(accepted));
  return QDMI_SUCCESS;
}

} // namespace

extern "C" int MC_QDMI_device_initialize() {
  const auto injection =
      injected(MC_OP_INITIALIZE, kMulticoreAnyDetail, NoCore);
  if (injection && *injection < 0) {
    return *injection;
  }
  record("initialize");
  return injection.value_or(QDMI_SUCCESS);
}

extern "C" int MC_QDMI_device_finalize() {
  const auto injection = injected(MC_OP_FINALIZE, kMulticoreAnyDetail, NoCore);
  if (injection && *injection < 0) {
    return *injection;
  }
  record("finalize");
  return injection.value_or(QDMI_SUCCESS);
}

extern "C" int MC_QDMI_device_session_alloc(QDMI_Device_Session *session) {
  if (session == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const auto injection =
      injected(MC_OP_SESSION_ALLOC, kMulticoreAnyDetail, NoCore);
  if (injection && *injection < 0) {
    return *injection;
  }
  FixtureState &fixture = state();
  auto created = std::make_unique<QDMI_Device_Session_impl_d>();
  created->id = static_cast<int>(fixture.sessions.size()) + 1;
  *session = created.get();
  fixture.sessions.push_back(std::move(created));
  ++fixture.liveSessions;
  record("session_alloc " + std::to_string((*session)->id));
  return injection.value_or(QDMI_SUCCESS);
}

extern "C" int
MC_QDMI_device_session_set_parameter(QDMI_Device_Session session,
                                     QDMI_Device_Session_Parameter param,
                                     size_t size, const void *value) {
  if (session == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const bool childDevice = param == QDMI_DEVICE_SESSION_PARAMETER_CHILDDEVICE;
  // A CHILDDEVICE call is matched against the core it selects.
  int targetCore = session->core;
  if (childDevice && value != nullptr && size == sizeof(QDMI_Child_Device)) {
    targetCore = coreOf(value).value_or(session->core);
  }
  const auto injection =
      injected(MC_OP_SESSION_SET_PARAMETER, param, targetCore);
  if (injection && *injection < 0) {
    return *injection;
  }
  if (!isStringParameter(param) && !childDevice) {
    return QDMI_ERROR_NOTSUPPORTED;
  }
  if (value == nullptr) {
    return QDMI_SUCCESS;
  }
  if (session->initialized) {
    return QDMI_ERROR_BADSTATE;
  }
  if (childDevice) {
    if (size != sizeof(QDMI_Child_Device)) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    const auto core = coreOf(value);
    if (!core) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    session->core = *core;
  } else {
    const auto *text = static_cast<const char *>(value);
    if (size == 0 || std::memchr(text, '\0', size) == nullptr) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    // Not operator[] or insert_or_assign: their std::piecewise_construct is a
    // unique symbol (see the top of this file).
    const auto [entry, inserted] = session->parameters.emplace(param, text);
    if (!inserted) {
      entry->second = text;
    }
  }
  return injection.value_or(QDMI_SUCCESS);
}

extern "C" int MC_QDMI_device_session_init(QDMI_Device_Session session) {
  if (session == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const auto injection =
      injected(MC_OP_SESSION_INIT, kMulticoreAnyDetail, session->core);
  if (injection && *injection < 0) {
    return *injection;
  }
  if (session->initialized) {
    return QDMI_ERROR_BADSTATE;
  }
  session->initialized = true;
  record("session_init " + std::to_string(session->id));
  return injection.value_or(QDMI_SUCCESS);
}

extern "C" void MC_QDMI_device_session_free(QDMI_Device_Session session) {
  if (session == nullptr) {
    return;
  }
  if (session->freed) {
    record("session_double_free " + std::to_string(session->id));
    return;
  }
  session->freed = true;
  --state().liveSessions;
  record("session_free " + std::to_string(session->id));
}

extern "C" int MC_QDMI_device_session_query_device_property(
    QDMI_Device_Session session, QDMI_Device_Property prop, size_t size,
    void *value, size_t *size_ret) {
  if (session == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const auto injection =
      injected(MC_OP_QUERY_DEVICE_PROPERTY, prop, session->core);
  if (injection && *injection < 0) {
    return *injection;
  }
  if (!session->initialized) {
    return QDMI_ERROR_BADSTATE;
  }
  int status = QDMI_SUCCESS;
  switch (prop) {
  case QDMI_DEVICE_PROPERTY_NAME: {
    const std::string name = nameOf(session->core);
    status = answer(name.c_str(), name.size() + 1, size, value, size_ret);
    break;
  }
  case QDMI_DEVICE_PROPERTY_LIBRARYVERSION: {
    const std::string &version = state().libraryVersion;
    status = answer(version.data(), version.size(), size, value, size_ret);
    break;
  }
  case QDMI_DEVICE_PROPERTY_CHILDDEVICES:
    status = answerChildDevices(*session, size, value, size_ret);
    break;
  case QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS: {
    const std::array<QDMI_Program_Format, 1> formats{QDMI_PROGRAM_FORMAT_QASM2};
    status = answer(formats.data(), sizeof(formats), size, value, size_ret);
    break;
  }
  default:
    return QDMI_ERROR_NOTSUPPORTED;
  }
  if (status < 0) {
    return status;
  }
  return injection.value_or(status);
}

extern "C" int MC_QDMI_device_session_query_site_property(
    QDMI_Device_Session session, QDMI_Site /*site*/,
    QDMI_Site_Property /*prop*/, size_t /*size*/, void * /*value*/,
    size_t * /*size_ret*/) {
  if (session == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  record("query_site_property " + std::to_string(session->id));
  return QDMI_ERROR_NOTSUPPORTED;
}

extern "C" int MC_QDMI_device_session_query_operation_property(
    QDMI_Device_Session session, QDMI_Operation /*operation*/,
    size_t /*num_sites*/, const QDMI_Site * /*sites*/, size_t /*num_params*/,
    const double * /*params*/, QDMI_Operation_Property /*prop*/,
    size_t /*size*/, void * /*value*/, size_t * /*size_ret*/) {
  if (session == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  record("query_operation_property " + std::to_string(session->id));
  return QDMI_ERROR_NOTSUPPORTED;
}

extern "C" int
MC_QDMI_device_session_create_device_job(QDMI_Device_Session session,
                                         QDMI_Device_Job *job) {
  if (session == nullptr || job == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const auto injection =
      injected(MC_OP_CREATE_JOB, kMulticoreAnyDetail, session->core);
  if (injection && *injection < 0) {
    return *injection;
  }
  if (!session->initialized || session->freed) {
    return QDMI_ERROR_BADSTATE;
  }
  *job = newJob(session);
  record("job_create " + std::to_string((*job)->id));
  return injection.value_or(QDMI_SUCCESS);
}

#if MQSS_MULTICORE_HAS_REATTACHMENT
// Scoped to the session's own core and configured device (its BASEURL): a
// Job of another core, or of another config line, is not found.
extern "C" int MC_QDMI_device_session_retrieve_device_job_by_id(
    QDMI_Device_Session session, const char *job_id, QDMI_Device_Job *job) {
  if (session == nullptr || job_id == nullptr || job == nullptr ||
      *job_id == '\0') {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (!session->initialized) {
    return QDMI_ERROR_BADSTATE;
  }
  const QDMI_Device_Job_impl_d *original = nullptr;
  for (const auto &owned : state().jobs) {
    if (!owned->retrieved && owned->jobId == job_id &&
        owned->session->core == session->core &&
        baseUrlOf(*owned->session) == baseUrlOf(*session)) {
      original = owned.get();
      break;
    }
  }
  if (original == nullptr) {
    return QDMI_ERROR_NOTFOUND;
  }
  QDMI_Device_Job retrieved = newJob(session);
  retrieved->jobId = original->jobId;
  retrieved->retrieved = true;
  retrieved->format = original->format;
  retrieved->program = original->program;
  retrieved->batch = original->batch;
  retrieved->shots = original->shots;
  retrieved->status = original->status;
  record("job_retrieve " + std::to_string(retrieved->id) + " " +
         retrieved->jobId);
  *job = retrieved;
  return QDMI_SUCCESS;
}
#endif

extern "C" int MC_QDMI_device_job_set_parameter(QDMI_Device_Job job,
                                                QDMI_Device_Job_Parameter param,
                                                size_t size,
                                                const void *value) {
  if (!usable(job) || !isJobParameter(param)) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (param != QDMI_DEVICE_JOB_PARAMETER_PROGRAMFORMAT &&
      param != QDMI_DEVICE_JOB_PARAMETER_PROGRAM &&
      param != QDMI_DEVICE_JOB_PARAMETER_SHOTSNUM) {
    return QDMI_ERROR_NOTSUPPORTED;
  }
  if (value == nullptr) {
    return QDMI_SUCCESS; // a support probe
  }
  if (job->retrieved || job->status != QDMI_JOB_STATUS_CREATED) {
    return QDMI_ERROR_BADSTATE;
  }
  const std::string id = std::to_string(job->id);
  switch (param) {
  case QDMI_DEVICE_JOB_PARAMETER_PROGRAMFORMAT: {
    if (size != sizeof(QDMI_Program_Format)) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    QDMI_Program_Format format{};
    std::memcpy(&format, value, sizeof(format));
    if (format < 0 || format >= QDMI_PROGRAM_FORMAT_MAX) {
      return QDMI_ERROR_NOTSUPPORTED;
    }
    const auto injection =
        injected(MC_OP_SET_FORMAT, format, job->session->core);
    if (injection && *injection < 0) {
      return *injection;
    }
    if (state().parentBatchOnly &&
        job->session->core == kMulticoreTargetParent &&
        format != QDMI_PROGRAM_FORMAT_BATCHJOB) {
      return QDMI_ERROR_NOTSUPPORTED;
    }
    // The accepted batch list is kept, as a device may keep its handles.
    job->format = format;
    record("format_set " + id + " " + std::to_string(format));
    return injection.value_or(QDMI_SUCCESS);
  }
  case QDMI_DEVICE_JOB_PARAMETER_PROGRAM: {
    const auto injection =
        injected(MC_OP_SET_PROGRAM, kMulticoreAnyDetail, job->session->core);
    if (injection && *injection < 0) {
      return *injection;
    }
    const int status = setJobProgram(job, size, value);
    if (status < 0) {
      return status;
    }
    record("program_set " + id);
    return injection.value_or(QDMI_SUCCESS);
  }
  default: { // SHOTSNUM
    if (size != sizeof(std::size_t)) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    std::memcpy(&job->shots, value, sizeof(std::size_t));
    return QDMI_SUCCESS;
  }
  }
}

extern "C" int MC_QDMI_device_job_query_property(QDMI_Device_Job job,
                                                 QDMI_Device_Job_Property prop,
                                                 size_t size, void *value,
                                                 size_t *size_ret) {
  if (!usable(job)) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const auto injection =
      injected(MC_OP_QUERY_JOB_PROPERTY, prop, job->session->core);
  if (injection && *injection < 0) {
    return *injection;
  }
  switch (prop) {
  case QDMI_DEVICE_JOB_PROPERTY_ID:
    return answer(job->jobId.c_str(), job->jobId.size() + 1, size, value,
                  size_ret);
  case QDMI_DEVICE_JOB_PROPERTY_PROGRAMFORMAT: {
    if (!job->format) {
      return QDMI_ERROR_BADSTATE;
    }
    const auto format = static_cast<QDMI_Program_Format>(*job->format);
    return answer(&format, sizeof(format), size, value, size_ret);
  }
  case QDMI_DEVICE_JOB_PROPERTY_PROGRAM:
    if (job->format == QDMI_PROGRAM_FORMAT_BATCHJOB) {
      if (!job->batch) {
        return QDMI_ERROR_BADSTATE;
      }
      return answer(job->batch->data(),
                    job->batch->size() * sizeof(QDMI_Device_Job), size, value,
                    size_ret);
    }
    if (!job->program) {
      return QDMI_ERROR_BADSTATE;
    }
    return answer(job->program->data(), job->program->size(), size, value,
                  size_ret);
  case QDMI_DEVICE_JOB_PROPERTY_SHOTSNUM:
    return answer(&job->shots, sizeof(job->shots), size, value, size_ret);
  default:
    return QDMI_ERROR_NOTSUPPORTED;
  }
}

extern "C" int MC_QDMI_device_job_submit(QDMI_Device_Job job) {
  if (!usable(job)) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const auto injection =
      injected(MC_OP_SUBMIT, kMulticoreAnyDetail, job->session->core);
  if (injection && *injection < 0) {
    return *injection;
  }
  if (job->retrieved || job->status != QDMI_JOB_STATUS_CREATED) {
    return QDMI_ERROR_BADSTATE;
  }
  FixtureState &fixture = state();
  if (job->format == QDMI_PROGRAM_FORMAT_BATCHJOB) {
    if (!job->batch) {
      return QDMI_ERROR_BADSTATE;
    }
    for (QDMI_Device_Job member : *job->batch) {
      if (!usable(member)) {
        return QDMI_ERROR_INVALIDARGUMENT;
      }
      if (member->status != QDMI_JOB_STATUS_CREATED) {
        return QDMI_ERROR_BADSTATE;
      }
    }
    const QDMI_Job_Status next =
        fixture.holdBatches ? QDMI_JOB_STATUS_RUNNING : QDMI_JOB_STATUS_DONE;
    job->status = fixture.failBatches ? QDMI_JOB_STATUS_FAILED : next;
    for (QDMI_Device_Job member : *job->batch) {
      member->status = next;
    }
  } else {
    if (fixture.batchOnly && job->session->core >= 0) {
      return QDMI_ERROR_PERMISSIONDENIED;
    }
    if (!job->program) {
      return QDMI_ERROR_BADSTATE;
    }
    job->status = QDMI_JOB_STATUS_DONE;
  }
  record("submit " + std::to_string(job->id));
  if (const auto accepted = injected(MC_OP_SUBMIT_ACCEPTED, kMulticoreAnyDetail,
                                     job->session->core)) {
    return *accepted;
  }
  return injection.value_or(QDMI_SUCCESS);
}

extern "C" int MC_QDMI_device_job_cancel(QDMI_Device_Job job) {
  if (!usable(job)) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (inLiveBatch(job)) {
    return QDMI_ERROR_NOTSUPPORTED; // constants.h: members cannot be cancelled
  }
  settle(*job);
  if (job->status == QDMI_JOB_STATUS_CREATED ||
      job->status == QDMI_JOB_STATUS_DONE ||
      job->status == QDMI_JOB_STATUS_CANCELED ||
      job->status == QDMI_JOB_STATUS_FAILED) {
    return QDMI_ERROR_BADSTATE;
  }
  job->status = QDMI_JOB_STATUS_CANCELED;
  record("cancel " + std::to_string(job->id));
  return QDMI_SUCCESS;
}

extern "C" int MC_QDMI_device_job_check(QDMI_Device_Job job,
                                        QDMI_Job_Status *status) {
  if (!usable(job) || status == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  settle(*job);
  *status = job->status;
  return QDMI_SUCCESS;
}

extern "C" int MC_QDMI_device_job_wait(QDMI_Device_Job job,
                                       size_t /*timeout*/) {
  if (!usable(job)) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (job->status == QDMI_JOB_STATUS_CREATED) {
    return QDMI_ERROR_BADSTATE;
  }
  if (job->status == QDMI_JOB_STATUS_RUNNING && state().holdBatches) {
    return QDMI_ERROR_TIMEOUT;
  }
  settle(*job);
  return QDMI_SUCCESS;
}

extern "C" int MC_QDMI_device_job_get_results(QDMI_Device_Job job,
                                              QDMI_Job_Result result,
                                              size_t size, void *data,
                                              size_t *size_ret) {
  if (!usable(job)) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (job->format == QDMI_PROGRAM_FORMAT_BATCHJOB) {
    return QDMI_ERROR_NOTSUPPORTED; // constants.h: no results of a batch Job
  }
  settle(*job);
  if (job->status != QDMI_JOB_STATUS_DONE) {
    return QDMI_ERROR_BADSTATE;
  }
  switch (result) {
  case QDMI_JOB_RESULT_SHOTS: {
    std::string shots;
    for (std::size_t i = 0; i < job->shots; ++i) {
      shots += i == 0 ? "0" : ",0";
    }
    return answer(shots.c_str(), shots.size() + 1, size, data, size_ret);
  }
  case QDMI_JOB_RESULT_HIST_KEYS:
    return answer("0", 2, size, data, size_ret);
  case QDMI_JOB_RESULT_HIST_VALUES:
    return answer(&job->shots, sizeof(job->shots), size, data, size_ret);
  default:
    return QDMI_ERROR_NOTSUPPORTED;
  }
}

extern "C" void MC_QDMI_device_job_free(QDMI_Device_Job job) {
  if (job == nullptr || !knownJob(job)) {
    return;
  }
  const std::string id = std::to_string(job->id);
  if (job->freed) {
    record("job_double_free " + id);
    return;
  }
  if (listedByLiveHolder(job)) {
    record("member_freed_before_batch " + id);
  }
  job->freed = true;
  --state().liveJobs;
  record("job_free " + id);
  if (state().throwOnJobFree) {
    throw std::runtime_error("mqss_test_multicore_device: job_free throws");
  }
}

// Control interface (MulticoreDeviceControl.h).

extern "C" void mqss_test_multicore_device_reset() { state() = FixtureState{}; }

extern "C" void mqss_test_multicore_device_inject(int op, int detail,
                                                  int target, int nth,
                                                  int status) {
  state().injections.push_back(Injection{.op = op,
                                         .detail = detail,
                                         .target = target,
                                         .nth = nth,
                                         .status = status});
}

extern "C" void
mqss_test_multicore_device_set_library_version(const char *bytes,
                                               std::size_t size) {
  state().libraryVersion.assign(bytes, size);
}

extern "C" void mqss_test_multicore_device_set_child_devices_mode(int mode) {
  state().childDevicesMode = mode;
}

extern "C" std::size_t mqss_test_multicore_device_event_count() {
  return state().events.size();
}

extern "C" const char *mqss_test_multicore_device_event(std::size_t index) {
  const auto &events = state().events;
  return index < events.size() ? events[index].c_str() : nullptr;
}

extern "C" std::size_t mqss_test_multicore_device_session_count() {
  return state().sessions.size();
}

extern "C" int mqss_test_multicore_device_session_core(int session) {
  const auto &sessions = state().sessions;
  if (session < 1 || static_cast<std::size_t>(session) > sessions.size()) {
    return -2;
  }
  return sessions[static_cast<std::size_t>(session) - 1]->core;
}

extern "C" const char *mqss_test_multicore_device_session_parameter(int session,
                                                                    int param) {
  const auto &sessions = state().sessions;
  if (session < 1 || static_cast<std::size_t>(session) > sessions.size()) {
    return nullptr;
  }
  const auto &parameters =
      sessions[static_cast<std::size_t>(session) - 1]->parameters;
  const auto found = parameters.find(param);
  return found != parameters.end() ? found->second.c_str() : nullptr;
}

extern "C" std::size_t mqss_test_multicore_device_live_sessions() {
  return state().liveSessions;
}

extern "C" void mqss_test_multicore_device_set_batch_only(int enabled) {
  state().batchOnly = enabled != 0;
}

extern "C" void mqss_test_multicore_device_set_accept_empty_batch(int enabled) {
  state().acceptEmptyBatch = enabled != 0;
}

extern "C" void mqss_test_multicore_device_throw_on_job_free(int enabled) {
  state().throwOnJobFree = enabled != 0;
}

extern "C" void mqss_test_multicore_device_hold_batches(int hold) {
  state().holdBatches = hold != 0;
}

extern "C" void mqss_test_multicore_device_set_parent_batch_only(int enabled) {
  state().parentBatchOnly = enabled != 0;
}

extern "C" void mqss_test_multicore_device_fail_batches(int enabled) {
  state().failBatches = enabled != 0;
}

extern "C" std::size_t mqss_test_multicore_device_live_jobs() {
  return state().liveJobs;
}

extern "C" int mqss_test_multicore_device_job_core(int job) {
  const auto &jobs = state().jobs;
  if (job < 1 || static_cast<std::size_t>(job) > jobs.size()) {
    return -2;
  }
  return jobs[static_cast<std::size_t>(job) - 1]->session->core;
}

extern "C" std::size_t mqss_test_multicore_device_batch_count() {
  return state().batches.size();
}

extern "C" int mqss_test_multicore_device_batch_owner(std::size_t batch) {
  const auto &batches = state().batches;
  return batch < batches.size() ? batches[batch].owner : -1;
}

extern "C" std::size_t
mqss_test_multicore_device_batch_size(std::size_t batch) {
  const auto &batches = state().batches;
  return batch < batches.size() ? batches[batch].members.size() : 0;
}

extern "C" int mqss_test_multicore_device_batch_member(std::size_t batch,
                                                       std::size_t index) {
  const auto &batches = state().batches;
  if (batch >= batches.size() || index >= batches[batch].members.size()) {
    return -1;
  }
  return batches[batch].members[index];
}
