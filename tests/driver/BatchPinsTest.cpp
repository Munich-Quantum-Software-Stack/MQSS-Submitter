/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Pin bookkeeping: each case ends with QDMI_job_free in both orders, with
// QDMI_session_free, and with QDMI_driver_shutdown. Every retained device Job
// must survive until the last Job pinning it is freed, and then be freed
// exactly once.

#include "JobTestSupport.h"

#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

class BatchPins : public JobTest,
                  public ::testing::WithParamInterface<Teardown> {
protected:
  [[nodiscard]] QDMI_Job batchJob() const {
    const QDMI_Job batch = create(parent());
    EXPECT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
    return batch;
  }
};

TEST_P(BatchPins, TwoBatchesShareAMember) {
  const QDMI_Job shared = create(child(0));
  const QDMI_Job first = batchJob();
  const QDMI_Job second = batchJob();
  ASSERT_EQ(setBatch(first, {shared}), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(second, {shared}), QDMI_SUCCESS);
  const int b = deviceJob(shared);
  const int x = deviceJob(first);
  const int y = deviceJob(second);
  tearDown(GetParam(), {first, second}, {shared});
  EXPECT_TRUE(freedBefore(x, b));
  EXPECT_TRUE(freedBefore(y, b));
  expectOrderlyFrees({b, x, y});
}

TEST_P(BatchPins, ReplacedListKeepsPinningItsMembers) {
  const QDMI_Job earlier = create(child(0));
  const QDMI_Job later = create(child(1));
  const QDMI_Job batch = batchJob();
  ASSERT_EQ(setBatch(batch, {earlier}), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {later}), QDMI_SUCCESS);
  const int b = deviceJob(earlier);
  const int c = deviceJob(later);
  const int a = deviceJob(batch);
  tearDown(GetParam(), {batch}, {earlier, later});
  EXPECT_TRUE(freedBefore(a, b));
  EXPECT_TRUE(freedBefore(a, c));
  expectOrderlyFrees({a, b, c});
}

TEST_P(BatchPins, RejectedReplacementLeavesTheEarlierListAndPins) {
  const QDMI_Job kept = create(child(0));
  const QDMI_Job refused = create(child(1));
  const QDMI_Job batch = batchJob();
  ASSERT_EQ(setBatch(batch, {kept}), QDMI_SUCCESS);
  mc_.inject(MC_OP_SET_PROGRAM, kMulticoreAnyDetail, kMulticoreTargetParent, 1,
             QDMI_ERROR_PERMISSIONDENIED);
  ASSERT_EQ(setBatch(batch, {refused}), QDMI_ERROR_PERMISSIONDENIED);
  std::vector<QDMI_Job> members;
  ASSERT_EQ(readBatch(batch, members), QDMI_SUCCESS);
  EXPECT_EQ(members, (std::vector<QDMI_Job>{kept}));
  const int b = deviceJob(kept);
  const int c = deviceJob(refused);
  const int a = deviceJob(batch);
  tearDown(GetParam(), {batch}, {kept}, {refused});
  EXPECT_TRUE(freedBefore(a, b));
  expectOrderlyFrees({a, b, c});
}

TEST_P(BatchPins, ListNamingAMemberTwice) {
  const QDMI_Job twice = create(child(1));
  const QDMI_Job batch = batchJob();
  ASSERT_EQ(setBatch(batch, {twice, twice}), QDMI_SUCCESS);
  const int b = deviceJob(twice);
  const int a = deviceJob(batch);
  tearDown(GetParam(), {batch}, {twice});
  EXPECT_TRUE(freedBefore(a, b));
  expectOrderlyFrees({a, b});
}

// The fixture keeps the batch running: nothing waits for it, and no member
// device Job is freed while the batch device Job holding it exists.
TEST_P(BatchPins, RunningBatch) {
  mc_.holdBatches(true);
  const QDMI_Job first = create(child(0));
  const QDMI_Job second = create(child(1));
  ASSERT_EQ(setProgram(first, "x"), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(second, "x"), QDMI_SUCCESS);
  const QDMI_Job batch = batchJob();
  ASSERT_EQ(setBatch(batch, {first, second}), QDMI_SUCCESS);
  ASSERT_EQ(submit(batch), QDMI_SUCCESS);
  QDMI_Job_Status status = QDMI_JOB_STATUS_CREATED;
  ASSERT_EQ(api().jobCheck(batch, &status), QDMI_SUCCESS);
  ASSERT_EQ(status, QDMI_JOB_STATUS_RUNNING);
  const int b = deviceJob(first);
  const int c = deviceJob(second);
  const int a = deviceJob(batch);
  tearDown(GetParam(), {batch}, {first, second});
  EXPECT_TRUE(freedBefore(a, b));
  EXPECT_TRUE(freedBefore(a, c));
  expectOrderlyFrees({a, b, c});
}

INSTANTIATE_TEST_SUITE_P(AllTeardowns, BatchPins,
                         ::testing::Values(Teardown::HoldersFirst,
                                           Teardown::MembersFirst,
                                           Teardown::SessionFree,
                                           Teardown::DriverShutdown),
                         teardownName);

} // namespace
} // namespace mqss::qdmi_driver::testing
