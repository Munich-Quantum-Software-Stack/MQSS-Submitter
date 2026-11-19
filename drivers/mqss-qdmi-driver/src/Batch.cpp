/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "Batch.h"

#include "Jobs.h"
#include "Qdmi.h"
#include "Session.h"
#include "TestHooks.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <utility>
#include <vector>

namespace mqss::qdmi_driver {
namespace {

// Handle `index` of a batch list, read on its own: `value` need not be
// aligned for QDMI_Job.
QDMI_Job handleAt(const void *value, std::size_t index) {
  QDMI_Job handle = nullptr;
  std::memcpy(static_cast<void *>(&handle),
              static_cast<const std::byte *>(value) +
                  (index * sizeof(QDMI_Job)),
              sizeof(QDMI_Job));
  return handle;
}

// The batch-list checks, run when a list is set and again at submit, since
// members can be freed or submitted in between. A list fails with
// QDMI_ERROR_INVALIDARGUMENT if:
//  1. its size is not a multiple of sizeof(QDMI_Job) (an empty list passes,
//     and the device decides);
//  2. a handle is not in the batch Job's session registry (a lookup only: an
//     unknown pointer is never dereferenced);
//  3. a member's Device is neither the batch Job's Device nor one of its
//     children; or
//  4. a member is itself a batch Job, or holds pins.
// Check 4, with jobSetParameter refusing BATCHJOB on a pinned Job, keeps a
// Job that holds pins from ever being pinned. Pins therefore never form a
// cycle and are one level deep, so freeing every Job that holds pins releases
// every pin.

// Check 3: the batch Job's Device, or one of that Device's children.
bool onBatchDevice(const JobRecord &batch, QDMI_Device device) {
  const auto &children = batch.device->children;
  // No std::ranges algorithms (see the unloading rule in Qdmi.h).
  return device == batch.device ||
         std::find( // NOLINT(modernize-use-ranges)
             children.begin(), children.end(), device) != children.end();
}

// Checks 3 and 4 for a member found in the registry (check 2). Check 4 keeps
// out nested batches and any Job that holds pins, whatever its current
// format.
bool acceptableMember(const JobRecord &batch, const JobRecord &member) {
  return onBatchDevice(batch, member.device) &&
         member.format != QDMI_PROGRAM_FORMAT_BATCHJOB &&
         member.heldPins.empty();
}

// The record `handle` names in the batch Job's session registry, or nullptr.
// A lookup only: `handle` is never dereferenced.
JobRecord *inSession(const JobRecord &batch, QDMI_Job handle) {
  const auto &registry = batch.session->registry;
  const auto found = registry.find(handle);
  return found == registry.end() ? nullptr : found->second;
}

// The batch-list checks 1-4 for `size` bytes at `value`.
bool listPassesChecks(const JobRecord &batch, const void *value,
                      std::size_t size) {
  if (size % sizeof(QDMI_Job) != 0) {
    return false;
  }
  for (std::size_t i = 0; i < size / sizeof(QDMI_Job); ++i) {
    const JobRecord *member = inSession(batch, handleAt(value, i));
    if (member == nullptr || !acceptableMember(batch, *member)) {
      return false;
    }
  }
  return true;
}

} // namespace

int forwardBatchList(JobRecord &batch, const void *value, std::size_t size) {
  if (!listPassesChecks(batch, value, size)) {
    return QDMI_ERROR_INVALIDARGUMENT; // step 1: the batch-list checks
  }
  const std::size_t count = size / sizeof(QDMI_Job);
  // Step 2: everything recording the list needs. Nothing below allocates.
  checkpoint("batch.before_bookkeeping");
  std::vector<BatchMember> list;
  list.reserve(count);
  std::vector<QDMI_Device_Job> deviceJobs;
  deviceJobs.reserve(count);
  batch.heldPins.reserve(batch.heldPins.size() + count);
  // Step 3: translate, and let the device validate the list.
  for (std::size_t i = 0; i < count; ++i) {
    QDMI_Job handle = handleAt(value, i);
    JobRecord *member = inSession(batch, handle);
    list.push_back(BatchMember{.handle = handle, .record = member});
    deviceJobs.push_back(member->deviceJob);
  }
  const int status = functionsOf(batch).jobSetParameter(
      batch.deviceJob, QDMI_DEVICE_JOB_PARAMETER_PROGRAM,
      count * sizeof(QDMI_Device_Job),
      programData(static_cast<const void *>(deviceJobs.data()),
                  count * sizeof(QDMI_Device_Job)));
  if (status < 0) {
    return status; // nothing recorded or pinned
  }
  // Step 4: record the list and pin its members.
  batch.batchList = std::move(list);
  for (const BatchMember &member : *batch.batchList) {
    ++member.record->pinCount;
    batch.heldPins.push_back(member.record);
  }
  return status;
}

// In order: a retrieved or submitted batch Job, or one without a batch list,
// is QDMI_ERROR_BADSTATE (step 1); the batch-list checks run again (step 2); a
// retrieved or submitted member is QDMI_ERROR_BADSTATE (step 3); then the
// device submits (step 4). A failed check never reaches the device, and
// nothing after the device's accepted submit can fail.
int submitBatch(JobRecord &batch) {
  if (batch.origin == JobOrigin::Retrieved || batch.submitted ||
      !batch.batchList) {
    return QDMI_ERROR_BADSTATE; // step 1
  }
  for (const BatchMember &member : *batch.batchList) {
    // Step 2. Check 2 also requires the handle to still name the record it
    // named at set: a freed member's record is kept while it is pinned, so
    // comparing against it is safe.
    if (inSession(batch, member.handle) != member.record ||
        !acceptableMember(batch, *member.record)) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
  }
  for (const BatchMember &member : *batch.batchList) {
    if (member.record->origin == JobOrigin::Retrieved ||
        member.record->submitted) {
      return QDMI_ERROR_BADSTATE; // step 3
    }
  }
  const int status = functionsOf(batch).jobSubmit(batch.deviceJob); // step 4
  if (status < 0) {
    return status;
  }
  batch.submitted = true;
  for (const BatchMember &member : *batch.batchList) {
    member.record->submitted = true;
  }
  return status;
}

} // namespace mqss::qdmi_driver
