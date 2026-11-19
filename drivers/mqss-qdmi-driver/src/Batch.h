/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include "Jobs.h"

#include <cstddef>

namespace mqss::qdmi_driver {

// Forwards `size` bytes at `value` as the batch list of `batch`: runs the
// batch-list checks, allocates everything recording the list needs, then
// translates each member to its device Job and sets that array as the batch
// device Job's PROGRAM. Only once the device accepts it is the list recorded
// and its members pinned.
int forwardBatchList(JobRecord &batch, const void *value, std::size_t size);

// QDMI_job_submit of a Job whose recorded format is BATCHJOB. On success the
// batch Job and every member are marked submitted; on failure the Driver's
// records are unchanged and the submit may be retried.
int submitBatch(JobRecord &batch);

} // namespace mqss::qdmi_driver
