/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Submitting a batch Job.

#include "JobTestSupport.h"

#include <array>
#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

class BatchSubmit : public JobTest {
protected:
  // A child Job with a Payload, ready to be a member.
  [[nodiscard]] QDMI_Job member(std::size_t core) const {
    const QDMI_Job job = create(child(core));
    EXPECT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
    EXPECT_EQ(setProgram(job, "OPENQASM 2.0;"), QDMI_SUCCESS);
    return job;
  }
  // A batch Job on the parent whose list the device accepted.
  [[nodiscard]] QDMI_Job batchOf(const std::vector<QDMI_Job> &members) const {
    const QDMI_Job batch = create(parent());
    EXPECT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
    EXPECT_EQ(setBatch(batch, members), QDMI_SUCCESS);
    return batch;
  }
  [[nodiscard]] std::size_t submits(QDMI_Job job) const {
    return happened("submit " + std::to_string(deviceJob(job)));
  }
};

TEST_F(BatchSubmit, SubmitsChildJobsAndEachMembersResultsAreReadable) {
  const QDMI_Job a = member(0);
  const QDMI_Job b = member(1);
  const QDMI_Job batch = batchOf({a, b});
  ASSERT_EQ(submit(batch), QDMI_SUCCESS);
  EXPECT_EQ(submits(batch), 1U);
  for (const QDMI_Job job : {a, b}) {
    ASSERT_EQ(api().jobWait(job, 0), QDMI_SUCCESS);
    std::array<char, 8> shots{};
    EXPECT_EQ(api().jobGetResults(job, QDMI_JOB_RESULT_SHOTS, shots.size(),
                                  shots.data(), nullptr),
              QDMI_SUCCESS);
  }
  std::size_t bytes = 0;
  EXPECT_EQ(
      api().jobGetResults(batch, QDMI_JOB_RESULT_SHOTS, 0, nullptr, &bytes),
      QDMI_ERROR_NOTSUPPORTED); // the device's code (constants.h)
}

TEST_F(BatchSubmit, BatchWithoutAListIsBadState) {
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  EXPECT_EQ(submit(batch), QDMI_ERROR_BADSTATE);
  EXPECT_TRUE(eventsStartingWith(events(), "submit").empty());
}

TEST_F(BatchSubmit, NonBatchChangedToBatchHasNoListAndIsBadState) {
  const QDMI_Job job = member(0);
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  EXPECT_EQ(submit(job), QDMI_ERROR_BADSTATE);
  EXPECT_TRUE(eventsStartingWith(events(), "submit").empty());
}

TEST_F(BatchSubmit, SecondSubmitIsBadState) {
  const QDMI_Job batch = batchOf({member(0)});
  ASSERT_EQ(submit(batch), QDMI_SUCCESS);
  EXPECT_EQ(submit(batch), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(submits(batch), 1U);
}

TEST_F(BatchSubmit, SubmittedBatchMarksEveryMemberSubmitted) {
  const QDMI_Job a = member(0);
  const QDMI_Job batch = batchOf({a});
  ASSERT_EQ(submit(batch), QDMI_SUCCESS);
  const auto log = events();
  EXPECT_EQ(setProgram(a, "y"), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(setFormat(a, QDMI_PROGRAM_FORMAT_QASM3), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(submit(a), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(setBatch(batch, {a}), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(events(), log); // nothing reached the device
}

TEST_F(BatchSubmit, DirectlySubmittedMemberIsBadState) {
  const QDMI_Job a = member(0);
  const QDMI_Job batch = batchOf({a});
  ASSERT_EQ(submit(a), QDMI_SUCCESS);
  EXPECT_EQ(submit(batch), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(submits(batch), 0U);
}

TEST_F(BatchSubmit, FailedDeviceSubmitKeepsThePinsAndCanBeRetried) {
  const QDMI_Job a = member(0);
  const QDMI_Job batch = batchOf({a});
  mc_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kMulticoreTargetParent, 1,
             QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(submit(batch), QDMI_ERROR_PERMISSIONDENIED);
  // Still pinned: jobSetParameter's check 5 refuses to make it a batch Job.
  EXPECT_EQ(setFormat(a, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(submit(batch), QDMI_SUCCESS);
  EXPECT_EQ(submits(batch), 1U);
}

TEST_F(BatchSubmit, MemberFreedAfterAFailedSubmitFailsTheRetry) {
  const QDMI_Job a = member(0);
  const QDMI_Job batch = batchOf({a});
  const int memberId = deviceJob(a);
  const int batchId = deviceJob(batch);
  mc_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kMulticoreTargetParent, 1,
             QDMI_ERROR_PERMISSIONDENIED);
  ASSERT_EQ(submit(batch), QDMI_ERROR_PERMISSIONDENIED);
  free(a);
  EXPECT_EQ(freed(memberId), 0U); // deferred: the batch still pins it
  // No injection is left, so a forwarded submit would have succeeded and
  // been recorded: none was.
  EXPECT_EQ(submit(batch), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(happened("submit " + std::to_string(batchId)), 0U);
  free(batch);
  EXPECT_TRUE(freedBefore(batchId, memberId));
  expectOrderlyFrees({memberId, batchId});
}

// A member freed after its list was set is caught at submit even when a new
// Job has been given its address. Whether the allocator reuses the address is
// up to it, so the case skips otherwise.
TEST_F(BatchSubmit, MemberWhoseAddressWasReusedFailsTheRecheck) {
  const QDMI_Job a = member(0);
  const QDMI_Job batch = batchOf({a});
  free(a);
  bool reused = false;
  for (int attempt = 0; attempt < 16 && !reused; ++attempt) {
    reused = create(child(0)) == a;
  }
  if (!reused) {
    GTEST_SKIP() << "the allocator did not reuse the freed Job's address";
  }
  EXPECT_EQ(submit(batch), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(submits(batch), 0U);
}

TEST_F(BatchSubmit, ParentOwnAndDuplicateMembersAreSubmitted) {
  const QDMI_Job own = create(parent());
  ASSERT_EQ(setProgram(own, "x"), QDMI_SUCCESS);
  const QDMI_Job twice = member(1);
  const QDMI_Job batch = batchOf({own, twice, twice});
  EXPECT_EQ(submit(batch), QDMI_SUCCESS);
}

TEST_F(BatchSubmit, BatchOnlyDeviceTakesChildJobsInABatch) {
  mc_.setBatchOnly(true);
  const QDMI_Job direct = member(0);
  EXPECT_EQ(submit(direct), QDMI_ERROR_PERMISSIONDENIED); // the device's
  const QDMI_Job batch = batchOf({member(0), member(1)});
  EXPECT_EQ(submit(batch), QDMI_SUCCESS);
}

TEST_F(BatchSubmit, EmptyBatchIsSubmittedWhenTheDeviceAcceptsIt) {
  mc_.setAcceptEmptyBatch(true);
  const QDMI_Job batch = batchOf({});
  EXPECT_EQ(submit(batch), QDMI_SUCCESS);
  EXPECT_EQ(submits(batch), 1U);
}

TEST_F(BatchSubmit, MemberCancelIsTheDevicesNotSupported) {
  mc_.holdBatches(true);
  const QDMI_Job a = member(0);
  const QDMI_Job batch = batchOf({a});
  ASSERT_EQ(submit(batch), QDMI_SUCCESS);
  EXPECT_EQ(api().jobCancel(a), QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(api().jobWait(batch, 1), QDMI_ERROR_TIMEOUT);
  mc_.holdBatches(false);
  EXPECT_EQ(api().jobWait(batch, 0), QDMI_SUCCESS);
}

#if MQSS_TEST_HAS_REATTACHMENT
TEST_F(BatchSubmit, RetrievedMemberIsBadState) {
  const QDMI_Job original = member(0);
  QDMI_Job retrieved = nullptr;
  ASSERT_EQ(
      api().sessionRetrieveJobById(child(0), id(original).c_str(), &retrieved),
      QDMI_SUCCESS);
  const QDMI_Job batch = batchOf({retrieved}); // the device accepts it
  EXPECT_EQ(submit(batch), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(submits(batch), 0U);
}

TEST_F(BatchSubmit, RetrievedBatchCannotBeSubmittedOrReadBack) {
  const QDMI_Job batch = batchOf({member(0)});
  ASSERT_EQ(submit(batch), QDMI_SUCCESS);
  QDMI_Job retrieved = nullptr;
  ASSERT_EQ(
      api().sessionRetrieveJobById(parent(), id(batch).c_str(), &retrieved),
      QDMI_SUCCESS);
  EXPECT_EQ(submit(retrieved), QDMI_ERROR_BADSTATE);
  std::vector<QDMI_Job> members;
  EXPECT_EQ(readBatch(retrieved, members), QDMI_ERROR_NOTSUPPORTED);
}
#endif

} // namespace
} // namespace mqss::qdmi_driver::testing
