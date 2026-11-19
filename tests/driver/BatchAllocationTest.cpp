/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// An allocation failure before the batch bookkeeping: OUTOFMEM, no device
// PROGRAM set, nothing recorded or pinned, and no device Job leaked.

#include "JobTestSupport.h"

#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

using BatchAllocation = JobTest;

TEST_F(BatchAllocation, FailureAtSetRecordsAndForwardsNothing) {
  const QDMI_Job member = create(child(0));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  const int memberId = deviceJob(member);
  const int batchId = deviceJob(batch);
  hooks_.armCheckpoint("batch.before_bookkeeping", 1);
  EXPECT_EQ(setBatch(batch, {member}), QDMI_ERROR_OUTOFMEM);
  EXPECT_EQ(happened("program_set " + std::to_string(batchId)), 0U);
  std::vector<QDMI_Job> members;
  EXPECT_EQ(readBatch(batch, members), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(submit(batch), QDMI_ERROR_BADSTATE); // no list: no device submit
  free(member);                                  // not pinned: freed at once
  EXPECT_EQ(freed(memberId), 1U);
  session_->free();
  expectOrderlyFrees({memberId, batchId});
}

// The pending list's forward fails: BATCHJOB stays, the list is dropped.
TEST_F(BatchAllocation, FailureOnThePendingListKeepsTheFormat) {
  const QDMI_Job member = create(child(1));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setBatch(batch, {member}), QDMI_SUCCESS);
  const int batchId = deviceJob(batch);
  hooks_.armCheckpoint("batch.before_bookkeeping", 1);
  EXPECT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB),
            QDMI_ERROR_OUTOFMEM);
  EXPECT_EQ(happened("format_set " + std::to_string(batchId) + " 9"), 1U);
  EXPECT_EQ(happened("program_set " + std::to_string(batchId)), 0U);
  QDMI_Program_Format format = QDMI_PROGRAM_FORMAT_MAX;
  ASSERT_EQ(readFormat(batch, format), QDMI_SUCCESS);
  EXPECT_EQ(format, QDMI_PROGRAM_FORMAT_BATCHJOB);
  std::vector<QDMI_Job> members;
  EXPECT_EQ(readBatch(batch, members), QDMI_ERROR_BADSTATE);
}

TEST_F(BatchAllocation, FailureOnAReplacementKeepsTheEarlierList) {
  const QDMI_Job kept = create(child(0));
  const QDMI_Job refused = create(child(1));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {kept}), QDMI_SUCCESS);
  const int keptId = deviceJob(kept);
  const int refusedId = deviceJob(refused);
  const int batchId = deviceJob(batch);
  hooks_.armCheckpoint("batch.before_bookkeeping", 1);
  EXPECT_EQ(setBatch(batch, {refused}), QDMI_ERROR_OUTOFMEM);
  std::vector<QDMI_Job> members;
  ASSERT_EQ(readBatch(batch, members), QDMI_SUCCESS);
  EXPECT_EQ(members, (std::vector<QDMI_Job>{kept}));
  EXPECT_EQ(mc_.batches().size(), 1U);
  EXPECT_EQ(submit(batch), QDMI_SUCCESS); // the earlier list still works
  free(refused);                          // never pinned
  EXPECT_EQ(freed(refusedId), 1U);
  session_->free();
  EXPECT_TRUE(freedBefore(batchId, keptId));
  expectOrderlyFrees({keptId, refusedId, batchId});
}

TEST_F(BatchAllocation, RetryAfterTheFailureSucceeds) {
  const QDMI_Job member = create(child(0));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  hooks_.armCheckpoint("batch.before_bookkeeping", 1);
  ASSERT_EQ(setBatch(batch, {member}), QDMI_ERROR_OUTOFMEM);
  ASSERT_EQ(setBatch(batch, {member}), QDMI_SUCCESS);
  EXPECT_EQ(submit(batch), QDMI_SUCCESS);
}

} // namespace
} // namespace mqss::qdmi_driver::testing
