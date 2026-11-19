/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include "DeviceLibrary.h"
#include "Qdmi.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

struct QDMI_Session_impl_d;

namespace mqss::qdmi_driver {
struct JobRecord;
} // namespace mqss::qdmi_driver

// A client QDMI_Job: only a link to its record, which outlives it while a
// batch pins its device Job.
struct QDMI_Job_impl_d {
  mqss::qdmi_driver::JobRecord *record = nullptr;
};

namespace mqss::qdmi_driver {

enum class JobOrigin : std::uint8_t { Created, Retrieved };

// One entry of a batch list: the client handle as the client set it, and the
// record it named then.
struct BatchMember {
  QDMI_Job handle = nullptr;
  JobRecord *record = nullptr;
};

// The Driver's record of one client Job.
struct JobRecord {
  QDMI_Session session = nullptr;
  QDMI_Device device = nullptr;
  QDMI_Device_Job deviceJob = nullptr;
  std::unique_ptr<QDMI_Job_impl_d> client; // null once the client Job is freed
  JobOrigin origin = JobOrigin::Created;
  // The last PROGRAMFORMAT the device accepted.
  std::optional<QDMI_Program_Format> format;
  // With the format unset: bytes set before any format, never forwarded yet.
  std::optional<std::vector<std::byte>> pendingProgram;
  // Under BATCHJOB: the last batch list the device accepted.
  std::optional<std::vector<BatchMember>> batchList;
  bool submitted = false;
  std::size_t pinCount = 0;          // batch lists that pin this device Job
  std::vector<JobRecord *> heldPins; // members of every accepted batch list
  bool deviceJobFreed = false;
};

// QDMI_device_create_job and the QDMI_job_* functions.
int deviceCreateJob(QDMI_Device device, QDMI_Job *job);
#if MQSS_QDMI_DRIVER_HAS_REATTACHMENT
int sessionRetrieveJobById(QDMI_Device device, const char *jobId,
                           QDMI_Job *job);
#endif
int jobSetParameter(QDMI_Job job, QDMI_Job_Parameter param, std::size_t size,
                    const void *value);
int jobQueryProperty(QDMI_Job job, QDMI_Job_Property prop, std::size_t size,
                     void *value, std::size_t *sizeRet);
int jobSubmit(QDMI_Job job);
int jobCancel(QDMI_Job job);
int jobCheck(QDMI_Job job, QDMI_Job_Status *status);
int jobWait(QDMI_Job job, std::size_t timeout);
int jobGetResults(QDMI_Job job, QDMI_Job_Result result, std::size_t size,
                  void *data, std::size_t *sizeRet);
void jobFree(QDMI_Job job) noexcept;

// The record of a client Job in any live session's registry; nullptr for an
// unknown handle, which is never dereferenced.
JobRecord *findLiveJob(QDMI_Job job);
const DeviceFunctions &functionsOf(const JobRecord &record);
// The address to forward as a PROGRAM of `size` bytes at `data`: never null,
// so the device sees an empty PROGRAM and not a support probe. The Driver
// never rejects an empty PROGRAM itself; the device decides.
const void *programData(const void *data, std::size_t size);
// Frees a record's device Job once.
void freeDeviceJob(JobRecord &record) noexcept;
// Drops a record from its session.
void eraseRecord(QDMI_Session_impl_d &session,
                 const JobRecord *record) noexcept;
// For session_free: frees every Job of the session.
void freeSessionJobs(QDMI_Session_impl_d &session) noexcept;

} // namespace mqss::qdmi_driver
