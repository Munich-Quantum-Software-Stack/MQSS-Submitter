/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// A hand-written, dlopen-loadable stand-in for a QDMI Driver. It exports the
// client interface the library calls (session, Device, Site, Operation and
// Job functions) plus the `QDMI_driver_init`/`QDMI_driver_shutdown`
// convention. Unlike the real vendored example Driver (used for the
// happy-path tests), it also exports `mqss_test_instrumented_driver_counters`,
// so tests can observe call counts the real example Driver has no way to
// expose, and `mqss_test_instrumented_driver_set_scenario` (see
// InstrumentedScenario.h).

#include "InstrumentedScenario.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

using mqss::submitter::testing::fixtures::InstrumentedChildList;
using mqss::submitter::testing::fixtures::InstrumentedScenario;
using mqss::submitter::testing::fixtures::kChildForeign;
using mqss::submitter::testing::fixtures::kChildNull;
using mqss::submitter::testing::fixtures::kInstrumentedMaxChildren;
using mqss::submitter::testing::fixtures::kInstrumentedMaxCouplingEntries;
using mqss::submitter::testing::fixtures::kInstrumentedMaxDevices;
// Tests read these through InstrumentedScenarioControl.h.
using Counters = mqss::submitter::testing::fixtures::InstrumentedCounters;

Counters &counters() {
  static Counters instance;
  return instance;
}

InstrumentedScenario &scenario() {
  static InstrumentedScenario instance;
  return instance;
}

// One slot per session parameter (QDMI_SESSION_PARAMETER_TOKEN == 0
// through QDMI_SESSION_PARAMETER_PROJECTID == 5), so tests can spy on
// exactly which enumerator/value pairs reached QDMI_session_set_parameter
// without this fixture depending on any vendored QDMI header.
constexpr std::size_t kSessionParameterSlots = 6;

struct SessionParameterSlot {
  bool wasSet = false;
  std::array<char, 256> value{};
};

std::array<SessionParameterSlot, kSessionParameterSlots> &
sessionParameterSlots() {
  static std::array<SessionParameterSlot, kSessionParameterSlots> instance;
  return instance;
}

constexpr int SessionPropertyDevices = 0;
constexpr int DevicePropertyName = 0;
constexpr int DevicePropertyStatus = 2;
constexpr int DevicePropertyLibraryVersion = 3;
constexpr int DevicePropertySites = 5;
constexpr int DevicePropertyOperations = 6;
constexpr int DevicePropertyCouplingMap = 7;
constexpr int DevicePropertyPulseSupport = 9;
constexpr int DevicePropertyLengthUnit = 10;
constexpr int DevicePropertyLengthScaleFactor = 11;
constexpr int DevicePropertyDurationUnit = 12;
constexpr int DevicePropertyMinAtomDistance = 14;
constexpr int DevicePropertySupportedProgramFormats = 15;
constexpr int DevicePropertyChildDevices = 16;
constexpr int DevicePropertyQueueLength = 17;
constexpr int DevicePropertyCustom1 = 999999995;

constexpr int OperationPropertyMeanShuttlingSpeed = 10;

// QDMI_SITE_PROPERTY_T's enumerators this fixture answers.
constexpr int SitePropertyXCoordinate = 4;
constexpr int SitePropertyXExtent = 8;

// QDMI_ERROR_NOTSUPPORTED -- what a real Driver reports for a property it
// does not implement, so this fixture's own DURATIONSCALEFACTOR
// gap exercises `queryScaleFactor`'s documented `NotSupported` -> `1.0`
// default the same way a real Driver's gap would.
constexpr int QdmiErrorNotFound = -5;
constexpr int QdmiErrorInvalidArgument = -7;
constexpr int QdmiErrorNotSupported = -9;
constexpr int QdmiErrorBadState = -10;
constexpr int QdmiErrorTimeout = -11;

// How long `QDMI_job_wait` actually blocks (real wall-clock time, holding
// `jobsMutex()`) before reporting a not-yet-finished Job as timed out --
// deliberately independent of the caller's requested timeout, so tests
// stay fast while still observing a real, mutex-held block on a sibling
// Job's `QDMI_job_check`.
constexpr std::chrono::milliseconds kFixtureWaitBlockDuration{200};

// QDMI_PROGRAM_FORMAT_BATCHJOB's raw enumerator (see PayloadFormat.cpp's
// mapping table): the format value that switches a job into batch mode.
constexpr int ProgramFormatBatchJob = 9;

// QDMI_JOB_PARAMETER_T's enumerators, stable across every supported Spec
// Version.
constexpr int JobParameterProgramFormat = 0;
constexpr int JobParameterProgram = 1;
constexpr int JobParameterShotsNum = 2;

// QDMI_JOB_PROPERTY_T's enumerators.
constexpr int JobPropertyId = 0;
constexpr int JobPropertyProgramFormat = 1;
constexpr int JobPropertyProgram = 2;
constexpr int JobPropertyShotsNum = 3;
constexpr int JobPropertyQueuePosition = 4;

// QDMI_JOB_RESULT_T's enumerators this fixture implements.
constexpr int JobResultShots = 0;
constexpr int JobResultHistKeys = 1;
constexpr int JobResultHistValues = 2;

// A fixed, repeating bitstring pattern a Done Job's Shots cycle through --
// deterministic (unlike the real example Device's random per-bit
// results), so tests can assert on an exact, hand-computed counts()/shots()
// distribution rather than only on internal consistency between the two.
constexpr std::array<const char *, 4> kFakeShotPattern = {"00", "01", "00",
                                                          "11"};

// QDMI_JOB_STATUS_T's enumerators.
constexpr int JobStatusCreated = 0;
constexpr int JobStatusRunning = 3;
constexpr int JobStatusDone = 4;
constexpr int JobStatusCanceled = 5;
constexpr int JobStatusQueued = 2;
constexpr int JobStatusFailed = 6;
// A value QDMI_JOB_STATUS_T does not define, for a Driver that breaks the
// contract.
constexpr int JobStatusUndefined = 42;

// Sentinel shot counts this fixture treats as behavior switches rather than
// real shot counts, so tests can obtain a Job whose status never advances
// (the timeout and blocking-wait tests) or one that reports Queued (the queue
// position test) without depending on real timing or randomness.
constexpr std::uint64_t kNeverCompletingShotsSentinel = 999999;
constexpr std::uint64_t kQueuedShotsSentinel = 888888;
// A Job that ends Failed, and one whose QDMI_job_check reports a status QDMI
// does not define.
constexpr std::uint64_t kFailedShotsSentinel = 555555;
constexpr std::uint64_t kUndefinedStatusShotsSentinel = 444444;
// counts()'s length-mismatch fault injection: these two sentinels force
// QDMI_job_get_results to report deliberately unequal-length HIST_KEYS/
// HIST_VALUES lists, one longer in each direction.
constexpr std::uint64_t kMismatchMoreKeysThanValuesSentinel = 777777;
constexpr std::uint64_t kMismatchMoreValuesThanKeysSentinel = 666666;
// setNumShots()/JobRequest propagation tests: a real Driver can refuse a
// shot count it does not like even though the call shape is otherwise valid.
constexpr std::uint64_t kRejectedNumShotsSentinel =
    std::numeric_limits<std::uint64_t>::max();
constexpr std::size_t kFakeQueuePosition = 7;

struct FakeJob {
  int status = JobStatusCreated;
  int programFormat = 0;
  std::vector<char> program;
  std::uint64_t shotsNum = 0;
  std::string id;
  // Populated once the Job transitions to Done, from `kFakeShotPattern`
  // cycled `shotsNum` times -- empty for every other status, so results
  // queried before completion (or after cancellation) find nothing to
  // return.
  std::vector<std::string> shotResults;
  // Set once `programFormat` is set to `ProgramFormatBatchJob`; `program`'s
  // bytes are then reinterpreted as `batchMembers` instead of opaque
  // payload bytes.
  bool isBatch = false;
  std::vector<void *> batchMembers;
};

std::mutex &jobsMutex() {
  static std::mutex instance;
  return instance;
}

// Pointers into this pool (`FakeJob*`) are handed out as opaque `QDMI_Job`
// handles; `unique_ptr` keeps each `FakeJob`'s address stable even as the
// pool itself grows or shrinks.
std::vector<std::unique_ptr<FakeJob>> &jobPool() {
  static std::vector<std::unique_ptr<FakeJob>> instance;
  return instance;
}

int nextJobIndex = 0;

FakeJob *asJob(void *job) { return static_cast<FakeJob *>(job); }

constexpr const char *kSupportedVersion = "1.3.3";
constexpr const char *kDeviceName = "Instrumented Fake Device";
constexpr const char *kLengthUnit = "um";
constexpr double kLengthScaleFactor = 0.01;
constexpr const char *kDurationUnit = "us";
constexpr std::uint64_t kMinAtomDistance = 500;
constexpr std::size_t kQueueLength = 3;
constexpr double kCustom1 = 2.5;
// Duration scale factor is deliberately left unset, defaulting to 1.0
// (Device::durationScaleFactor's own documented default), so this raw value
// scaled by lengthScaleFactor/durationScaleFactor (0.01/1.0) still round-trips
// through a non-unit composite scale factor.
constexpr std::uint64_t kMeanShuttlingSpeed = 250;

int fakeOperation = 0;

// One fake Site reporting a negative X coordinate (the only signed Site
// metric) and an X extent, so both of Site's length-scaled wire types
// round-trip through kLengthScaleFactor -- the real example Device reports
// neither.
constexpr std::int64_t kXCoordinate = -40;
constexpr std::uint64_t kXExtent = 30;

int fakeSite = 0;
// A real QDMI_PROGRAM_FORMAT_T enumerator (QASM2 == 0) followed by a bogus
// one no version of the Spec defines, so the "an unrecognized entry
// surfaces as CIRCUIT_FORMAT_UNSPECIFIED without dropping the rest of the
// list" behavior has a real property to exercise against -- the real
// example Driver never reports one.
constexpr std::array<int, 2> kSupportedProgramFormats = {0, 424242};

int fakeSession = 0;
// Pool Devices: DEVICES lists handles into this array, chosen by the
// scenario; `foreignDevice` is a handle DEVICES never lists.
std::array<int, kInstrumentedMaxDevices> devicePool{};
int foreignDevice = 0;

void *poolHandle(int index) {
  return &devicePool.at(static_cast<std::size_t>(index));
}

// -1 for a handle outside the pool.
int poolIndexOf(const void *device) {
  for (std::size_t i = 0; i < devicePool.size(); ++i) {
    if (&devicePool.at(i) == device) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void *childHandle(int entry) {
  if (entry == kChildNull) {
    return nullptr;
  }
  if (entry == kChildForeign) {
    return &foreignDevice;
  }
  return poolHandle(entry);
}

const char *libraryVersionText() {
  const auto &version = scenario().libraryVersion;
  return version.front() != '\0' ? version.data() : kSupportedVersion;
}

const char *deviceNameText(int index) {
  if (index < 0) {
    return kDeviceName;
  }
  const auto &name = scenario().names.at(static_cast<std::size_t>(index));
  return name.front() != '\0' ? name.data() : kDeviceName;
}

int respondChildList(const InstrumentedChildList &list, std::size_t size,
                     void *value, std::size_t *sizeRet) {
  const std::size_t count = std::min(list.count, kInstrumentedMaxChildren);
  const std::size_t firstBytes = list.reportedBytesOverride != 0
                                     ? list.reportedBytesOverride
                                     : count * sizeof(void *);
  if (value == nullptr) {
    if (list.firstCallStatus < 0) {
      return list.firstCallStatus;
    }
    if (sizeRet != nullptr) {
      *sizeRet = firstBytes;
    }
    return list.firstCallStatus;
  }
  if (list.secondCallStatus < 0) {
    return list.secondCallStatus;
  }
  auto *handles = static_cast<void **>(value);
  const std::size_t fits = std::min(count, size / sizeof(void *));
  for (std::size_t i = 0; i < fits; ++i) {
    handles[i] = childHandle(list.entries.at(i)); // NOLINT
  }
  if (sizeRet != nullptr && !list.secondCallLeavesSizeUnset) {
    *sizeRet = list.secondCallBytesOverride != 0 ? list.secondCallBytesOverride
                                                 : firstBytes;
  }
  return list.secondCallStatus;
}

int respondString(std::size_t size, void *value, std::size_t *sizeRet,
                  const char *text) {
  const std::size_t byteSize = std::strlen(text) + 1;
  if (sizeRet != nullptr) {
    *sizeRet = byteSize;
  }
  if (value != nullptr) {
    std::memcpy(value, text, std::min(size, byteSize));
  }
  return 0;
}

template <typename T>
int respondValue(std::size_t size, void *value, std::size_t *sizeRet,
                 const T &data) {
  if (sizeRet != nullptr) {
    *sizeRet = sizeof(T);
  }
  if (value != nullptr) {
    std::memcpy(value, &data, std::min(size, sizeof(T)));
  }
  return 0;
}

template <typename T, std::size_t N>
int respondList(std::size_t size, void *value, std::size_t *sizeRet,
                const std::array<T, N> &data) {
  constexpr std::size_t byteSize = N * sizeof(T);
  if (sizeRet != nullptr) {
    *sizeRet = byteSize;
  }
  if (value != nullptr) {
    std::memcpy(value, data.data(), std::min(size, byteSize));
  }
  return 0;
}

int respondBytes(std::size_t size, void *value, std::size_t *sizeRet,
                 const void *data, std::size_t byteSize) {
  if (sizeRet != nullptr) {
    *sizeRet = byteSize;
  }
  if (value != nullptr) {
    std::memcpy(value, data, std::min(size, byteSize));
  }
  return 0;
}

// Comma-joins `entries` the same way QDMI_JOB_RESULT_SHOTS/HIST_KEYS's wire
// shape does -- no trailing comma.
std::string joinCommaSeparated(const std::vector<std::string> &entries) {
  std::string joined;
  for (std::size_t i = 0; i < entries.size(); ++i) {
    if (i > 0) {
      joined += ',';
    }
    joined += entries[i];
  }
  return joined;
}

} // namespace

extern "C" {

const Counters *mqss_test_instrumented_driver_counters() { return &counters(); }

const SessionParameterSlot *mqss_test_instrumented_driver_session_parameters() {
  return sessionParameterSlots().data();
}

void mqss_test_instrumented_driver_set_scenario(
    const InstrumentedScenario *newScenario) {
  scenario() = newScenario != nullptr ? *newScenario : InstrumentedScenario{};
  counters() = Counters{};
}

int QDMI_driver_init() {
  ++counters().driverInitCount;
  return 0;
}

int QDMI_driver_shutdown() {
  if (counters().sessionFreeCount > 0) {
    counters().sessionWasFreedBeforeShutdown = true;
  }
  ++counters().driverShutdownCount;
  return 0;
}

int QDMI_session_alloc(void **session) {
  ++counters().sessionAllocCount;
  *session = &fakeSession;
  return 0;
}

int QDMI_session_set_parameter(void * /*session*/, int param, std::size_t size,
                               const void *value) {
  ++counters().sessionSetParameterCount;
  if (param >= 0 && static_cast<std::size_t>(param) < kSessionParameterSlots &&
      value != nullptr) {
    auto &slot = sessionParameterSlots().at(static_cast<std::size_t>(param));
    slot.wasSet = true;
    const auto *text = static_cast<const char *>(value);
    const std::size_t copyLength = std::min(size, slot.value.size() - 1);
    std::memcpy(slot.value.data(), text, copyLength);
    slot.value.at(copyLength) = '\0';
  }
  return 0;
}

int QDMI_session_init(void * /*session*/) {
  ++counters().sessionInitCount;
  return 0;
}

void QDMI_session_free(void * /*session*/) { ++counters().sessionFreeCount; }

int QDMI_session_query_session_property(void * /*session*/, int prop,
                                        std::size_t size, void *value,
                                        std::size_t *sizeRet) {
  if (prop != SessionPropertyDevices) {
    return -1;
  }
  const InstrumentedScenario &current = scenario();
  const std::size_t count =
      std::min(current.deviceCount, kInstrumentedMaxDevices);
  const std::size_t byteSize = current.devicesByteSizeOverride != 0
                                   ? current.devicesByteSizeOverride
                                   : count * sizeof(void *);
  if (sizeRet != nullptr) {
    *sizeRet = byteSize;
  }
  if (value != nullptr) {
    auto *handles = static_cast<void **>(value);
    const std::size_t fits = std::min(count, size / sizeof(void *));
    for (std::size_t i = 0; i < fits; ++i) {
      handles[i] = poolHandle(current.devices.at(i)); // NOLINT
    }
  }
  return 0;
}

int QDMI_device_query_device_property(void *device, int prop, std::size_t size,
                                      void *value, std::size_t *sizeRet) {
  const int index = poolIndexOf(device);
  if (prop == DevicePropertyName) {
    return respondString(size, value, sizeRet, deviceNameText(index));
  }
  if (prop == DevicePropertyLibraryVersion) {
    return respondString(size, value, sizeRet, libraryVersionText());
  }
  if (prop == DevicePropertyChildDevices) {
    ++counters().childDevicesQueryCount;
    if (index < 0) {
      return QdmiErrorNotSupported;
    }
    return respondChildList(
        scenario().children.at(static_cast<std::size_t>(index)), size, value,
        sizeRet);
  }
  if (prop == DevicePropertyLengthUnit) {
    return respondString(size, value, sizeRet, kLengthUnit);
  }
  if (prop == DevicePropertyLengthScaleFactor) {
    return respondValue(size, value, sizeRet, kLengthScaleFactor);
  }
  if (prop == DevicePropertyDurationUnit) {
    return respondString(size, value, sizeRet, kDurationUnit);
  }
  if (prop == DevicePropertySites) {
    const std::array<void *, 1> sites{&fakeSite};
    return respondList(size, value, sizeRet, sites);
  }
  if (prop == DevicePropertyOperations) {
    const std::array<void *, 1> operations{&fakeOperation};
    return respondList(size, value, sizeRet, operations);
  }
  if (prop == DevicePropertyCouplingMap && scenario().answersCouplingMap) {
    std::array<void *, kInstrumentedMaxCouplingEntries> coupling{};
    coupling.fill(&fakeSite);
    const std::size_t length =
        std::min(scenario().couplingMapLength, coupling.size());
    return respondBytes(size, value, sizeRet, coupling.data(),
                        length * sizeof(void *));
  }
  if (prop == DevicePropertyStatus && scenario().answersDeviceStatus) {
    return respondValue(size, value, sizeRet, scenario().deviceStatus);
  }
  if (prop == DevicePropertyPulseSupport && scenario().answersPulseSupport) {
    return respondValue(size, value, sizeRet, scenario().pulseSupportLevel);
  }
  if (prop == DevicePropertyMinAtomDistance) {
    return respondValue(size, value, sizeRet, kMinAtomDistance);
  }
  if (prop == DevicePropertySupportedProgramFormats) {
    return respondList(size, value, sizeRet, kSupportedProgramFormats);
  }
  if (prop == DevicePropertyQueueLength) {
    return respondValue(size, value, sizeRet, kQueueLength);
  }
  if (prop == DevicePropertyCustom1) {
    return respondValue(size, value, sizeRet, kCustom1);
  }
  return QdmiErrorNotSupported;
}

// Not part of the frozen bootstrap subset; only answers
// MEANSHUTTLINGSPEED for the one fake Operation this fixture reports, to
// exercise that property's composite length/duration scale-factor formula --
// every other property/operation combination is left unsupported.
int QDMI_device_query_operation_property(void * /*device*/, void *operation,
                                         std::size_t /*numSites*/,
                                         const void * /*sites*/,
                                         std::size_t /*numParams*/,
                                         const double * /*params*/, int prop,
                                         std::size_t size, void *value,
                                         std::size_t *sizeRet) {
  if (operation == &fakeOperation &&
      prop == OperationPropertyMeanShuttlingSpeed) {
    return respondValue(size, value, sizeRet, kMeanShuttlingSpeed);
  }
  return -1;
}

// Not part of the frozen bootstrap subset; only answers the one fake Site's
// X coordinate and X extent -- every other property/site combination is left
// unsupported.
int QDMI_device_query_site_property(void * /*device*/, void *site, int prop,
                                    std::size_t size, void *value,
                                    std::size_t *sizeRet) {
  if (site != &fakeSite) {
    return -1;
  }
  if (prop == SitePropertyXCoordinate) {
    return respondValue(size, value, sizeRet, kXCoordinate);
  }
  if (prop == SitePropertyXExtent) {
    return respondValue(size, value, sizeRet, kXExtent);
  }
  return -1;
}

// Job interface. Not part of the frozen bootstrap subset, but mandated
// symbols `DriverImpl::load` resolves unconditionally, so this fixture must
// export all of them even though each test exercises only some.

int QDMI_device_create_job(void * /*device*/, void **job) {
  ++counters().deviceCreateJobCount;
  const std::scoped_lock lock(jobsMutex());
  auto newJob = std::make_unique<FakeJob>();
  newJob->id = "instrumented-job-" + std::to_string(nextJobIndex++);
  *job = newJob.get();
  jobPool().push_back(std::move(newJob));
  return 0;
}

int QDMI_job_set_parameter(void *job, int param, std::size_t size,
                           const void *value) {
  ++counters().jobSetParameterCount;
  auto *fakeJob = asJob(job);
  const std::scoped_lock lock(jobsMutex());
  if (param == JobParameterProgramFormat) {
    if (value == nullptr || size < sizeof(int)) {
      return QdmiErrorInvalidArgument;
    }
    int format = 0;
    std::memcpy(&format, value, sizeof(int));
    if (format == ProgramFormatBatchJob && scenario().refusesBatchJobFormat) {
      return QdmiErrorNotSupported;
    }
    fakeJob->programFormat = format;
    fakeJob->isBatch = format == ProgramFormatBatchJob;
    return 0;
  }
  if (param == JobParameterProgram) {
    // A null value is a support probe; a non-null value of size zero is an
    // empty program, which device.h requires a device to reject.
    if (value == nullptr) {
      return 0;
    }
    if (size == 0 && !scenario().acceptsEmptyProgram) {
      return QdmiErrorInvalidArgument;
    }
    if (fakeJob->isBatch) {
      const auto rawHandles = static_cast<void *const *>(value);
      const std::size_t count = size / sizeof(void *);
      fakeJob->batchMembers.assign(rawHandles, rawHandles + count);
      return 0;
    }
    const auto *bytes = static_cast<const char *>(value);
    fakeJob->program.assign(bytes, bytes + size);
    return 0;
  }
  if (param == JobParameterShotsNum) {
    if (value == nullptr || size < sizeof(std::uint64_t)) {
      return QdmiErrorInvalidArgument;
    }
    std::uint64_t numShots = 0;
    std::memcpy(&numShots, value, sizeof(std::uint64_t));
    // Fault injection for Job::setNumShots()/JobRequest propagation tests:
    // a real Driver can refuse a shot count it does not like (e.g. exceeds
    // a hardware limit) even though the call shape is otherwise valid.
    if (numShots == kRejectedNumShotsSentinel) {
      return QdmiErrorInvalidArgument;
    }
    fakeJob->shotsNum = numShots;
    return 0;
  }
  return QdmiErrorNotSupported;
}

int QDMI_job_query_property(void *job, int prop, std::size_t size, void *value,
                            std::size_t *sizeRet) {
  auto *fakeJob = asJob(job);
  const std::scoped_lock lock(jobsMutex());
  if (prop == JobPropertyId) {
    return respondString(size, value, sizeRet, fakeJob->id.c_str());
  }
  if (prop == JobPropertyProgramFormat) {
    return respondValue(size, value, sizeRet, fakeJob->programFormat);
  }
  if (prop == JobPropertyProgram) {
    ++counters().jobProgramQueryCount;
    const std::size_t byteSize = scenario().programByteSizeOverride != 0
                                     ? scenario().programByteSizeOverride
                                     : fakeJob->program.size();
    if (sizeRet != nullptr) {
      *sizeRet = byteSize;
    }
    if (value != nullptr && size >= byteSize &&
        byteSize == fakeJob->program.size()) {
      std::memcpy(value, fakeJob->program.data(), byteSize);
    }
    return 0;
  }
  if (prop == JobPropertyShotsNum) {
    return respondValue(size, value, sizeRet, fakeJob->shotsNum);
  }
  if (prop == JobPropertyQueuePosition) {
    if (fakeJob->status != JobStatusQueued) {
      return QdmiErrorBadState;
    }
    return respondValue(size, value, sizeRet, kFakeQueuePosition);
  }
  return QdmiErrorNotSupported;
}

// Shared between a regular Job's own submit and a batch Job's per-member
// submit (QDMI_PROGRAM_FORMAT_BATCHJOB) -- both apply the same
// shot-count-sentinel-driven status transition. Caller already holds
// `jobsMutex()`.
void transitionToSubmittedStatus(FakeJob &fakeJob) {
  if (fakeJob.shotsNum == kNeverCompletingShotsSentinel) {
    fakeJob.status = JobStatusRunning;
  } else if (fakeJob.shotsNum == kQueuedShotsSentinel) {
    fakeJob.status = JobStatusQueued;
  } else if (fakeJob.shotsNum == kFailedShotsSentinel) {
    fakeJob.status = JobStatusFailed;
  } else if (fakeJob.shotsNum == kUndefinedStatusShotsSentinel) {
    fakeJob.status = JobStatusUndefined;
  } else if (fakeJob.shotsNum == kMismatchMoreKeysThanValuesSentinel ||
             fakeJob.shotsNum == kMismatchMoreValuesThanKeysSentinel) {
    fakeJob.status = JobStatusDone;
    fakeJob.shotResults = {"00", "01"};
  } else {
    fakeJob.status = JobStatusDone;
    fakeJob.shotResults.clear();
    fakeJob.shotResults.reserve(fakeJob.shotsNum);
    for (std::uint64_t i = 0; i < fakeJob.shotsNum; ++i) {
      fakeJob.shotResults.emplace_back(
          kFakeShotPattern.at(i % kFakeShotPattern.size()));
    }
  }
}

int QDMI_job_submit(void *job) {
  ++counters().jobSubmitCount;
  auto *fakeJob = asJob(job);
  const std::scoped_lock lock(jobsMutex());
  if (fakeJob->isBatch) {
    if (scenario().batchSubmitStatus != 0) {
      return scenario().batchSubmitStatus;
    }
    // A batch job containing an already-submitted member is QDMI_ERROR_
    // BADSTATE, per QDMI_PROGRAM_FORMAT_BATCHJOB's documented contract --
    // checked for every member before submitting any of them.
    for (void *memberRaw : fakeJob->batchMembers) {
      if (asJob(memberRaw)->status != JobStatusCreated) {
        return QdmiErrorBadState;
      }
    }
    for (void *memberRaw : fakeJob->batchMembers) {
      transitionToSubmittedStatus(*asJob(memberRaw));
    }
    return 0;
  }
  if (fakeJob->status != JobStatusCreated) {
    return QdmiErrorInvalidArgument;
  }
  transitionToSubmittedStatus(*fakeJob);
  return 0;
}

int QDMI_job_cancel(void *job) {
  auto *fakeJob = asJob(job);
  const std::scoped_lock lock(jobsMutex());
  // A batch job itself is never individually cancelable -- cancel its
  // constituent Jobs instead.
  if (fakeJob->isBatch) {
    return QdmiErrorNotSupported;
  }
  if (fakeJob->status == JobStatusDone) {
    return QdmiErrorInvalidArgument;
  }
  fakeJob->status = JobStatusCanceled;
  return 0;
}

int QDMI_job_check(void *job, int *status) {
  auto *fakeJob = asJob(job);
  const std::scoped_lock lock(jobsMutex());
  // A batch job itself carries no status of its own -- check its
  // constituent Jobs instead.
  if (fakeJob->isBatch) {
    return QdmiErrorNotSupported;
  }
  // Deliberately never advances a Running Job on its own: a Job left with
  // the "never completing" sentinel shot count stays Running forever, so
  // the timeout and blocking-wait tests are deterministic.
  *status = fakeJob->status;
  return 0;
}

// Blocks the calling thread while holding `jobsMutex()` -- the
// same mutex `QDMI_job_check`/`QDMI_job_submit`/`QDMI_job_cancel` take --
// so a concurrent call touching a sibling Job on this Driver is measurably
// delayed for as long as this call is in flight. This exercises the
// documented tradeoff that `Job::wait` can hold up other calls on the same
// Driver (see docs/usage.md).
int QDMI_job_wait(void *job, [[maybe_unused]] std::size_t timeout) {
  auto *fakeJob = asJob(job);
  const std::scoped_lock lock(jobsMutex());
  if (fakeJob->isBatch) {
    return QdmiErrorNotSupported;
  }
  if (fakeJob->status == JobStatusDone ||
      fakeJob->status == JobStatusCanceled ||
      fakeJob->status == JobStatusFailed ||
      fakeJob->status == JobStatusUndefined) {
    return 0;
  }
  // Not yet finished: this fixture never advances a Job on its own, so
  // waiting can never succeed here -- block for a fixed, test-friendly
  // duration (independent of the caller's requested `timeout`) and then
  // report a timeout, the same outcome a real Driver would eventually
  // report for a Job that outlives `timeout`.
  std::this_thread::sleep_for(kFixtureWaitBlockDuration);
  return QdmiErrorTimeout;
}

// Mirrors the real example Device's own QDMI_ERROR_INVALIDARGUMENT for
// "job has not finished" / "job was canceled" (client.h's documented
// contract for QDMI_job_get_results) -- results are only ever populated by
// `transitionToSubmittedStatus` when a Job reaches Done.
int QDMI_job_get_results(void *job, int result, std::size_t size, void *data,
                         std::size_t *sizeRet) {
  auto *fakeJob = asJob(job);
  const std::scoped_lock lock(jobsMutex());
  if (fakeJob->status != JobStatusDone) {
    return QdmiErrorInvalidArgument;
  }
  if (result == JobResultShots) {
    const std::string joined = joinCommaSeparated(fakeJob->shotResults);
    return respondString(size, data, sizeRet, joined.c_str());
  }
  if (result == JobResultHistKeys || result == JobResultHistValues) {
    std::vector<std::string> keys;
    std::vector<std::size_t> counts;
    for (const auto &shot : fakeJob->shotResults) {
      const auto it = std::find(keys.begin(), keys.end(), shot);
      if (it == keys.end()) {
        keys.push_back(shot);
        counts.push_back(1);
      } else {
        ++counts[static_cast<std::size_t>(it - keys.begin())];
      }
    }
    // Deliberately unequal-length lists for counts()'s fault-injection
    // tests -- a real Driver bug this fixture reproduces on demand rather
    // than by chance.
    if (fakeJob->shotsNum == kMismatchMoreKeysThanValuesSentinel) {
      keys.emplace_back("11");
    } else if (fakeJob->shotsNum == kMismatchMoreValuesThanKeysSentinel) {
      counts.push_back(99);
    }
    if (result == JobResultHistKeys) {
      const std::string joined = joinCommaSeparated(keys);
      return respondString(size, data, sizeRet, joined.c_str());
    }
    return respondBytes(size, data, sizeRet, counts.data(),
                        counts.size() * sizeof(std::size_t));
  }
  return QdmiErrorNotSupported;
}

// Creates a second, independently freeable `FakeJob` copying the
// found job's state, rather than handing back the same pointer -- mirrors a
// real Driver's retrieved handle being a distinct local object for the same
// remote job (freeing one must not invalidate the other, QDMI_job_free's own
// documented "does not necessarily delete the remote job").
int QDMI_session_retrieve_job_by_id(void * /*device*/, const char *jobId,
                                    void **job) {
  const std::scoped_lock lock(jobsMutex());
  for (const auto &entry : jobPool()) {
    if (entry->id == jobId) {
      auto copy = std::make_unique<FakeJob>(*entry);
      *job = copy.get();
      jobPool().push_back(std::move(copy));
      return 0;
    }
  }
  return QdmiErrorNotFound;
}

void QDMI_job_free(void *job) {
  ++counters().jobFreeCount;
  auto *fakeJob = asJob(job);
  const std::scoped_lock lock(jobsMutex());
  auto &pool = jobPool();
  const bool listedByABatch =
      std::find_if(pool.begin(), pool.end(), [job](const auto &entry) {
        return entry->isBatch &&
               std::find(entry->batchMembers.begin(), entry->batchMembers.end(),
                         job) != entry->batchMembers.end();
      }) != pool.end();
  if (listedByABatch) {
    ++counters().memberFreedBeforeBatchCount;
  }
  // Deliberately the classic, iterator-pair `std::find_if` rather than
  // `std::ranges::find_if`: the ranges overload's `begin`/`find_if`
  // customization-point objects compile to `STB_GNU_UNIQUE` symbols, which
  // the dynamic linker never reclaims -- permanently pinning this
  // dlopen-loaded module in memory even after `dlclose`, breaking
  // DriverImplTest's unload assertions.
  const auto it =
      std::find_if(pool.begin(), pool.end(), [fakeJob](const auto &entry) {
        return entry.get() == fakeJob;
      });
  if (it != pool.end()) {
    pool.erase(it);
  }
}

} // extern "C"
