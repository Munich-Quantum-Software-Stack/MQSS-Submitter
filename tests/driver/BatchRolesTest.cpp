/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Batch and member roles: a Job that holds pins is never pinned, and a pinned
// Job never holds pins. Here A lists B, then A changes to a non-batch format
// with a valid Payload while still pinning B.

#include "JobTestSupport.h"

#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <stdexcept>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

class BatchRoles : public JobTest,
                   public ::testing::WithParamInterface<Teardown> {
protected:
  BatchRoles() : a_(create(parent())), b_(create(child(0))) {
    if (setFormat(a_, QDMI_PROGRAM_FORMAT_BATCHJOB) != QDMI_SUCCESS ||
        setBatch(a_, {b_}) != QDMI_SUCCESS ||
        setFormat(a_, QDMI_PROGRAM_FORMAT_QASM2) != QDMI_SUCCESS ||
        setProgram(a_, "OPENQASM 2.0;") != QDMI_SUCCESS) {
      throw std::runtime_error("setting up A and B failed");
    }
    aId_ = deviceJob(a_);
    bId_ = deviceJob(b_);
  }
  QDMI_Job a_;
  QDMI_Job b_;
  int aId_ = 0;
  int bId_ = 0;
};

TEST_P(BatchRoles, PinnedJobCannotBecomeABatchJob) {
  EXPECT_EQ(setFormat(b_, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(happened("format_set " + std::to_string(bId_) + " 9"), 0U);
  QDMI_Program_Format format = QDMI_PROGRAM_FORMAT_MAX;
  EXPECT_EQ(readFormat(b_, format), QDMI_ERROR_BADSTATE); // still never set
}

TEST_P(BatchRoles, JobHoldingPinsCannotBeListed) {
  const QDMI_Job c = create(parent());
  ASSERT_EQ(setFormat(c, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  EXPECT_EQ(setBatch(c, {a_}), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(happened("program_set " + std::to_string(deviceJob(c))), 0U);
}

TEST_P(BatchRoles, EveryTeardownFreesAsDeviceJobBeforeBs) {
  tearDown(GetParam(), {a_}, {b_});
  EXPECT_TRUE(freedBefore(aId_, bId_));
  expectOrderlyFrees({aId_, bId_});
}

INSTANTIATE_TEST_SUITE_P(AllTeardowns, BatchRoles,
                         ::testing::Values(Teardown::HoldersFirst,
                                           Teardown::MembersFirst,
                                           Teardown::SessionFree,
                                           Teardown::DriverShutdown),
                         teardownName);

using BatchRolesAfterRelease = JobTest;

TEST_F(BatchRolesAfterRelease, PinnedJobBecomesABatchOnceItsHolderIsFreed) {
  const QDMI_Job a = create(parent());
  const QDMI_Job b = create(child(0));
  ASSERT_EQ(setFormat(a, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(a, {b}), QDMI_SUCCESS);
  free(a);
  EXPECT_EQ(setFormat(b, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
}

// Only held pins count: a Job that never had a list accepted, or had only an
// empty list accepted, can be a member after a change to another format.
TEST_F(BatchRolesAfterRelease, JobWithoutHeldPinsCanBeAMember) {
  mc_.setAcceptEmptyBatch(true);
  const QDMI_Job neverListed = create(parent());
  ASSERT_EQ(setFormat(neverListed, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(neverListed, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  const QDMI_Job emptyListed = create(parent());
  ASSERT_EQ(setFormat(emptyListed, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(emptyListed, {}), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(emptyListed, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  EXPECT_EQ(setBatch(batch, {neverListed, emptyListed}), QDMI_SUCCESS);
}

} // namespace
} // namespace mqss::qdmi_driver::testing
