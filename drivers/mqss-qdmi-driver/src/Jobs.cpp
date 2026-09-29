/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "Jobs.h"

#include "Batch.h"
#include "DriverState.h"
#include "Qdmi.h"
#include "Session.h"
#include "TestHooks.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace mqss::qdmi_driver {

// Client Job parameters and properties are forwarded as the device's own
// enumerators, which have the same values in every supported Spec Version.
static_assert(static_cast<int>(QDMI_JOB_PARAMETER_PROGRAMFORMAT) ==
              static_cast<int>(QDMI_DEVICE_JOB_PARAMETER_PROGRAMFORMAT));
static_assert(static_cast<int>(QDMI_JOB_PARAMETER_PROGRAM) ==
              static_cast<int>(QDMI_DEVICE_JOB_PARAMETER_PROGRAM));
static_assert(static_cast<int>(QDMI_JOB_PARAMETER_SHOTSNUM) ==
              static_cast<int>(QDMI_DEVICE_JOB_PARAMETER_SHOTSNUM));
static_assert(static_cast<int>(QDMI_JOB_PARAMETER_MAX) ==
              static_cast<int>(QDMI_DEVICE_JOB_PARAMETER_MAX));
static_assert(static_cast<int>(QDMI_JOB_PARAMETER_CUSTOM1) ==
              static_cast<int>(QDMI_DEVICE_JOB_PARAMETER_CUSTOM1));
static_assert(static_cast<int>(QDMI_JOB_PARAMETER_CUSTOM5) ==
              static_cast<int>(QDMI_DEVICE_JOB_PARAMETER_CUSTOM5));
static_assert(static_cast<int>(QDMI_JOB_PROPERTY_ID) ==
              static_cast<int>(QDMI_DEVICE_JOB_PROPERTY_ID));
static_assert(static_cast<int>(QDMI_JOB_PROPERTY_PROGRAMFORMAT) ==
              static_cast<int>(QDMI_DEVICE_JOB_PROPERTY_PROGRAMFORMAT));
static_assert(static_cast<int>(QDMI_JOB_PROPERTY_PROGRAM) ==
              static_cast<int>(QDMI_DEVICE_JOB_PROPERTY_PROGRAM));
static_assert(static_cast<int>(QDMI_JOB_PROPERTY_SHOTSNUM) ==
              static_cast<int>(QDMI_DEVICE_JOB_PROPERTY_SHOTSNUM));
static_assert(static_cast<int>(QDMI_JOB_PROPERTY_MAX) ==
              static_cast<int>(QDMI_DEVICE_JOB_PROPERTY_MAX));
static_assert(static_cast<int>(QDMI_JOB_PROPERTY_CUSTOM1) ==
              static_cast<int>(QDMI_DEVICE_JOB_PROPERTY_CUSTOM1));
static_assert(static_cast<int>(QDMI_JOB_PROPERTY_CUSTOM5) ==
              static_cast<int>(QDMI_DEVICE_JOB_PROPERTY_CUSTOM5));

namespace {

// Allocates the client Job for a device Job the device just handed out and
// adds it to the session's registry. If anything throws, the device Job is
// freed and the exception propagates; `out` is written only on success.
void publishJob(QDMI_Device device, QDMI_Device_Job deviceJob, JobOrigin origin,
                QDMI_Job &out) {
  QDMI_Session session = device->session;
  try {
    checkpoint("job.after_device_job");
    auto record = std::make_unique<JobRecord>();
    record->session = session;
    record->device = device;
    record->deviceJob = deviceJob;
    record->origin = origin;
    record->client = std::make_unique<QDMI_Job_impl_d>();
    record->client->record = record.get();
    QDMI_Job client = record->client.get();
    session->records.reserve(session->records.size() + 1);
    session->registry.emplace(client, record.get());
    session->records.push_back(std::move(record)); // reserved: no throw
    out = client;
  } catch (...) {
    // A cleanup that fails, even by throwing, never replaces the original
    // failure, which is rethrown.
    try {
      device->library->functions.jobFree(deviceJob);
    } catch (...) { // NOLINT(bugprone-empty-catch) -- keep the original
    }
    throw;
  }
}

// Forwards PROGRAM under the recorded format: as a batch list under BATCHJOB,
// unchanged otherwise.
int forwardProgram(JobRecord &record, const void *value, std::size_t size) {
  if (record.format == QDMI_PROGRAM_FORMAT_BATCHJOB) {
    return forwardBatchList(record, value, size);
  }
  return functionsOf(record).jobSetParameter(
      record.deviceJob, QDMI_DEVICE_JOB_PARAMETER_PROGRAM, size, value);
}

// Consume any pending program before forwarding it, so failures never replay
// it. Callers decide how to handle warnings.
int forwardPendingProgram(JobRecord &record) {
  if (!record.pendingProgram) {
    return QDMI_SUCCESS;
  }
  const std::vector<std::byte> program = std::move(*record.pendingProgram);
  record.pendingProgram.reset();
  return forwardProgram(record, programData(program.data(), program.size()),
                        program.size());
}

// Forwards PROGRAMFORMAT and, once the device accepts it, records it. Only
// BATCHJOB -> BATCHJOB keeps the batch list; any other format discards it.
// The first format set forwards a held pending program (as a batch list under
// BATCHJOB).
int setProgramFormat(JobRecord &record, QDMI_Program_Format format) {
  const int status = functionsOf(record).jobSetParameter(
      record.deviceJob, QDMI_DEVICE_JOB_PARAMETER_PROGRAMFORMAT, sizeof(format),
      &format);
  if (status < 0) {
    return status;
  }
  const std::optional<QDMI_Program_Format> previous = record.format;
  record.format = format;
  if (previous == QDMI_PROGRAM_FORMAT_BATCHJOB &&
      format != QDMI_PROGRAM_FORMAT_BATCHJOB) {
    record.batchList.reset(); // its pins stay until the Job is freed
    return status;
  }
  // Batch -> batch keeps the list; other -> batch has none. With nothing
  // pending, the device's own status is returned, a warning included, so this
  // check is not redundant with forwardPendingProgram's.
  if (previous || !record.pendingProgram) {
    return status;
  }
  // The accepted format stays recorded even if forwarding the program fails.
  const int forwarded = forwardPendingProgram(record);
  return forwarded < 0 ? forwarded : QDMI_SUCCESS;
}

// Sets PROGRAM: held as the pending program while no format is recorded, and
// forwarded under the recorded format otherwise.
int setProgram(JobRecord &record, const void *value, std::size_t size) {
  if (!record.format) {
    // Unchecked, even if empty: no format gives it a meaning yet.
    // Sized, then copied: the iterator-pair constructor pulls in
    // std::ranges::distance (see the unloading rule in Qdmi.h).
    std::vector<std::byte> program(size);
    if (size > 0) {
      std::memcpy(program.data(), value, size);
    }
    record.pendingProgram = std::move(program);
    return QDMI_SUCCESS;
  }
  return forwardProgram(record, value, size);
}

// A batch list read back from the record: the client handles as the client
// set them, under QDMI's query rules. Writes each handle on its own, so an
// unaligned buffer is fine.
int answerBatchList(const std::vector<BatchMember> &list, std::size_t size,
                    void *value, std::size_t *sizeRet) {
  const std::size_t bytes = list.size() * sizeof(QDMI_Job);
  if (value != nullptr) {
    if (size < bytes) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    auto *out = static_cast<std::byte *>(value);
    for (std::size_t i = 0; i < list.size(); ++i) {
      std::memcpy(out + (i * sizeof(QDMI_Job)),
                  static_cast<const void *>(&list[i].handle), sizeof(QDMI_Job));
    }
  }
  if (sizeRet != nullptr) {
    *sizeRet = bytes;
  }
  return QDMI_SUCCESS;
}

// Releases a record whose client Job is gone. While a batch pins its device
// Job it stays, and the last pin's release frees it; otherwise its device Job
// is freed first, then its pins are released, then the record is dropped.
// Never allocates.
void releaseRecord(QDMI_Session_impl_d &session, JobRecord &record) noexcept {
  if (record.pinCount > 0) {
    return;
  }
  freeDeviceJob(record);
  const std::vector<JobRecord *> pins = std::move(record.heldPins);
  eraseRecord(session, &record);
  for (JobRecord *pinned : pins) {
    if (--pinned->pinCount == 0 && !pinned->client) {
      releaseRecord(session, *pinned);
    }
  }
}

} // namespace

JobRecord *findLiveJob(QDMI_Job job) {
  if (job == nullptr) {
    return nullptr;
  }
  for (const auto &session : driverState().sessions) {
    const auto found = session->registry.find(job);
    if (found != session->registry.end()) {
      return found->second;
    }
  }
  return nullptr;
}

const DeviceFunctions &functionsOf(const JobRecord &record) {
  return record.device->library->functions;
}

const void *programData(const void *data, std::size_t size) {
  static constexpr std::byte EmptyProgram{};
  return size == 0 ? static_cast<const void *>(&EmptyProgram) : data;
}

void freeDeviceJob(JobRecord &record) noexcept {
  if (record.deviceJobFreed) {
    return;
  }
  record.deviceJobFreed = true;
  try {
    functionsOf(record).jobFree(record.deviceJob);
  } catch (...) { // NOLINT(bugprone-empty-catch) -- free the rest
  }
}

void eraseRecord(QDMI_Session_impl_d &session,
                 const JobRecord *record) noexcept {
  // No std::ranges algorithms (see the unloading rule in Qdmi.h).
  const auto found = std::find_if( // NOLINT(modernize-use-ranges)
      session.records.begin(), session.records.end(),
      [record](const std::unique_ptr<JobRecord> &owned) {
        return owned.get() == record;
      });
  if (found != session.records.end()) {
    session.records.erase(found);
  }
}

// Two passes. The first frees every Job that holds pins, whatever its format:
// its device Job, then its pins, freeing each deferred device Job whose last
// pin that was. Such a Job is never itself pinned, so this pass never waits on
// another pin. The second pass frees every other device Job. Never allocates.
void freeSessionJobs(QDMI_Session_impl_d &session) noexcept {
  for (const auto &record : session.records) {
    if (record->heldPins.empty()) {
      continue;
    }
    freeDeviceJob(*record);
    for (JobRecord *pinned : record->heldPins) {
      if (--pinned->pinCount == 0 && !pinned->client) {
        freeDeviceJob(*pinned);
      }
    }
    record->heldPins.clear();
  }
  for (const auto &record : session.records) {
    freeDeviceJob(*record);
  }
  session.registry.clear();
  session.records.clear();
}

int deviceCreateJob(QDMI_Device device, QDMI_Job *job) {
  if (device == nullptr || job == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  QDMI_Device_Job deviceJob = nullptr;
  const int status = device->library->functions.createDeviceJob(
      device->deviceSession, &deviceJob);
  if (status < 0) {
    return status;
  }
  publishJob(device, deviceJob, JobOrigin::Created, *job);
  return status;
}

#if MQSS_QDMI_DRIVER_HAS_REATTACHMENT
int sessionRetrieveJobById(QDMI_Device device, const char *jobId,
                           QDMI_Job *job) {
  if (device == nullptr || jobId == nullptr || job == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const auto retrieve = device->library->functions.retrieveDeviceJobById;
  if (retrieve == nullptr) {
    return QDMI_ERROR_NOTSUPPORTED;
  }
  QDMI_Device_Job deviceJob = nullptr;
  const int status = retrieve(device->deviceSession, jobId, &deviceJob);
  if (status < 0) {
    return status;
  }
  publishJob(device, deviceJob, JobOrigin::Retrieved, *job);
  return status;
}
#endif

// Checks, in order: (1) an unknown Job is QDMI_ERROR_INVALIDARGUMENT; (2) a
// null `value` is forwarded as a support probe and never changes the record;
// (3) a retrieved or submitted Job is QDMI_ERROR_BADSTATE; (4) PROGRAMFORMAT
// with the wrong size is QDMI_ERROR_INVALIDARGUMENT; (5) BATCHJOB on a Job
// that a batch pins is QDMI_ERROR_BADSTATE. A failed check is never forwarded
// and leaves the record unchanged.
int jobSetParameter(QDMI_Job job, QDMI_Job_Parameter param, std::size_t size,
                    const void *value) {
  JobRecord *record = findLiveJob(job);
  if (record == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT; // 1
  }
  const auto deviceParam = static_cast<QDMI_Device_Job_Parameter>(param);
  if (value == nullptr) {
    return functionsOf(*record).jobSetParameter(record->deviceJob, deviceParam,
                                                size, nullptr); // 2
  }
  if (record->origin == JobOrigin::Retrieved || record->submitted) {
    return QDMI_ERROR_BADSTATE; // 3
  }
  if (param == QDMI_JOB_PARAMETER_PROGRAMFORMAT) {
    if (size != sizeof(QDMI_Program_Format)) {
      return QDMI_ERROR_INVALIDARGUMENT; // 4
    }
    QDMI_Program_Format format{};
    std::memcpy(&format, value, sizeof(format));
    if (format == QDMI_PROGRAM_FORMAT_BATCHJOB && record->pinCount > 0) {
      return QDMI_ERROR_BADSTATE; // 5: a member cannot become a batch Job
    }
    return setProgramFormat(*record, format);
  }
  if (param == QDMI_JOB_PARAMETER_PROGRAM) {
    return setProgram(*record, value, size);
  }
  return functionsOf(*record).jobSetParameter(record->deviceJob, deviceParam,
                                              size, value);
}

// PROGRAM is answered from the record whenever the Driver holds the program;
// every other query is forwarded.
int jobQueryProperty(QDMI_Job job, QDMI_Job_Property prop, std::size_t size,
                     void *value, std::size_t *sizeRet) {
  JobRecord *record = findLiveJob(job);
  if (record == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  const DeviceFunctions &fn = functionsOf(*record);
  if (prop == QDMI_JOB_PROPERTY_PROGRAM) {
    if (record->format == QDMI_PROGRAM_FORMAT_BATCHJOB) {
      if (!record->batchList) {
        return QDMI_ERROR_BADSTATE; // never set
      }
      return answerBatchList(*record->batchList, size, value, sizeRet);
    }
    if (!record->format && record->pendingProgram) {
      return answerQuery(record->pendingProgram->data(),
                         record->pendingProgram->size(), size, value, sizeRet);
    }
    if (record->origin == JobOrigin::Retrieved) {
      // Its member device Jobs cannot be turned back into client Jobs.
      QDMI_Program_Format format{};
      const int status = fn.jobQueryProperty(
          record->deviceJob, QDMI_DEVICE_JOB_PROPERTY_PROGRAMFORMAT,
          sizeof(format), &format, nullptr);
      if (status < 0) {
        // Returned unchanged. Without the format, the Driver cannot rule out
        // a batch whose PROGRAM holds device handles.
        return status;
      }
      if (format == QDMI_PROGRAM_FORMAT_BATCHJOB) {
        return QDMI_ERROR_NOTSUPPORTED;
      }
    }
  }
  return fn.jobQueryProperty(record->deviceJob,
                             static_cast<QDMI_Device_Job_Property>(prop), size,
                             value, sizeRet);
}

// A Job whose recorded format is BATCHJOB is submitted by submitBatch. On
// success the Job is marked submitted; on failure nothing else changes and the
// submit may be retried.
int jobSubmit(QDMI_Job job) {
  JobRecord *record = findLiveJob(job);
  if (record == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (record->format == QDMI_PROGRAM_FORMAT_BATCHJOB) {
    return submitBatch(*record);
  }
  if (record->origin == JobOrigin::Retrieved || record->submitted) {
    return QDMI_ERROR_BADSTATE;
  }
  if (!record->format) {
    const int forwarded = forwardPendingProgram(*record);
    if (forwarded < 0) {
      return forwarded; // not submitted
    }
  }
  const int status = functionsOf(*record).jobSubmit(record->deviceJob);
  if (status >= 0) {
    record->submitted = true;
  }
  return status;
}

int jobCancel(QDMI_Job job) {
  const JobRecord *record = findLiveJob(job);
  if (record == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  return functionsOf(*record).jobCancel(record->deviceJob);
}

int jobCheck(QDMI_Job job, QDMI_Job_Status *status) {
  const JobRecord *record = findLiveJob(job);
  if (record == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  return functionsOf(*record).jobCheck(record->deviceJob, status);
}

int jobWait(QDMI_Job job, std::size_t timeout) {
  const JobRecord *record = findLiveJob(job);
  if (record == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  return functionsOf(*record).jobWait(record->deviceJob, timeout);
}

int jobGetResults(QDMI_Job job, QDMI_Job_Result result, std::size_t size,
                  void *data, std::size_t *sizeRet) {
  const JobRecord *record = findLiveJob(job);
  if (record == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  return functionsOf(*record).jobGetResults(record->deviceJob, result, size,
                                            data, sizeRet);
}

void jobFree(QDMI_Job job) noexcept {
  JobRecord *record = findLiveJob(job);
  if (record == nullptr) {
    return; // in no registry: ignored
  }
  QDMI_Session_impl_d &session = *record->session;
  session.registry.erase(job);
  record->client.reset();
  releaseRecord(session, *record);
}

} // namespace mqss::qdmi_driver
