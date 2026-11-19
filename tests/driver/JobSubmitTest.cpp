/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Non-batch submit and PROGRAM read-back.

#include "JobTestSupport.h"

#include <array>
#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

using JobSubmit = JobTest;

TEST_F(JobSubmit, DirectChildJobRunsAndReturnsResults) {
  const QDMI_Job job = create(child(0));
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(job, "OPENQASM 2.0;"), QDMI_SUCCESS);
  ASSERT_EQ(submit(job), QDMI_SUCCESS);
  EXPECT_EQ(happened("submit 1"), 1U);
  ASSERT_EQ(api().jobWait(job, 0), QDMI_SUCCESS);
  QDMI_Job_Status status = QDMI_JOB_STATUS_CREATED;
  ASSERT_EQ(api().jobCheck(job, &status), QDMI_SUCCESS);
  EXPECT_EQ(status, QDMI_JOB_STATUS_DONE);
  std::array<char, 8> shots{};
  EXPECT_EQ(api().jobGetResults(job, QDMI_JOB_RESULT_SHOTS, shots.size(),
                                shots.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(std::string(shots.data()), "0");
}

TEST_F(JobSubmit, SubmittedJobRejectsSettersAndASecondSubmit) {
  const QDMI_Job job = create(parent());
  ASSERT_EQ(setProgram(job, "x"), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(submit(job), QDMI_SUCCESS);
  const auto before = events();
  EXPECT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM3), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(setProgram(job, "y"), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(submit(job), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(events(), before); // nothing reached the device
}

TEST_F(JobSubmit, PendingProgramIsForwardedBeforeTheSubmit) {
  const QDMI_Job job = create(child(1));
  ASSERT_EQ(setProgram(job, "no format"), QDMI_SUCCESS);
  ASSERT_EQ(submit(job), QDMI_SUCCESS);
  EXPECT_TRUE(before("program_set 1", "submit 1"));
}

TEST_F(JobSubmit, RejectedPendingProgramStopsTheSubmitAndIsDropped) {
  const QDMI_Job job = create(child(1));
  ASSERT_EQ(setProgram(job, ""), QDMI_SUCCESS);
  EXPECT_EQ(submit(job), QDMI_ERROR_INVALIDARGUMENT); // the device's code
  EXPECT_EQ(happened("submit 1"), 0U);
  // Dropped: PROGRAM is the device's answer now, and the device holds none.
  std::string program = "unchanged";
  EXPECT_EQ(readProgram(job, program), QDMI_ERROR_BADSTATE);
  // A retry does not replay the rejected bytes, which would fail with
  // INVALIDARGUMENT again. The device's submit sees a Job without a program
  // and answers for itself.
  EXPECT_EQ(submit(job), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(happened("submit 1"), 0U);
  ASSERT_EQ(setProgram(job, "fixed"), QDMI_SUCCESS);
  EXPECT_EQ(submit(job), QDMI_SUCCESS);
}

TEST_F(JobSubmit, FailedDeviceSubmitChangesNothingAndCanBeRetried) {
  mc_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, 0, 1,
             QDMI_ERROR_PERMISSIONDENIED);
  const QDMI_Job job = create(child(0));
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(job, "x"), QDMI_SUCCESS);
  EXPECT_EQ(submit(job), QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(setProgram(job, "y"), QDMI_SUCCESS); // still settable
  EXPECT_EQ(submit(job), QDMI_SUCCESS);
}

TEST_F(JobSubmit, BatchOnlyDeviceRejectsADirectChildSubmitWithItsOwnCode) {
  mc_.setBatchOnly(true);
  const QDMI_Job onChild = create(child(0));
  const QDMI_Job onParent = create(parent());
  ASSERT_EQ(setProgram(onChild, "x"), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(onParent, "x"), QDMI_SUCCESS);
  EXPECT_EQ(submit(onChild), QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(submit(onParent), QDMI_SUCCESS);
}

TEST_F(JobSubmit, PendingProgramReadsBackUnderQdmiQueryRules) {
  const QDMI_Job job = create(parent());
  ASSERT_EQ(setProgram(job, "abc"), QDMI_SUCCESS);
  std::size_t bytes = 0;
  ASSERT_EQ(api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAM, 0, nullptr,
                                   &bytes),
            QDMI_SUCCESS);
  EXPECT_EQ(bytes, 3U);
  std::array<char, 2> tooSmall{};
  EXPECT_EQ(api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAM,
                                   tooSmall.size(), tooSmall.data(), nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  std::array<char, 3> exact{};
  EXPECT_EQ(api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAM, exact.size(),
                                   exact.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(std::string(exact.data(), exact.size()), "abc");
  EXPECT_TRUE(eventsStartingWith(events(), "program_set").empty());
}

TEST_F(JobSubmit, ProgramFormatIsAlwaysTheDevicesAnswer) {
  const QDMI_Job job = create(parent());
  QDMI_Program_Format format = QDMI_PROGRAM_FORMAT_MAX;
  EXPECT_EQ(api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAMFORMAT,
                                   sizeof(format), &format, nullptr),
            QDMI_ERROR_BADSTATE); // the device's code for "never set"
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM3), QDMI_SUCCESS);
  EXPECT_EQ(api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAMFORMAT,
                                   sizeof(format), &format, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(format, QDMI_PROGRAM_FORMAT_QASM3);
}

TEST_F(JobSubmit, BatchJobWithoutAListReadsBackBadState) {
  const QDMI_Job job = create(parent());
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  std::size_t bytes = 0;
  EXPECT_EQ(api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAM, 0, nullptr,
                                   &bytes),
            QDMI_ERROR_BADSTATE);
}

#if MQSS_TEST_HAS_REATTACHMENT
TEST_F(JobSubmit, RetrievedJobCannotBeSubmittedAndForwardsItsProgram) {
  const QDMI_Job original = create(child(0));
  ASSERT_EQ(setFormat(original, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(original, "kept"), QDMI_SUCCESS);
  ASSERT_EQ(submit(original), QDMI_SUCCESS);
  QDMI_Job retrieved = nullptr;
  ASSERT_EQ(api().sessionRetrieveJobById(child(0), "1", &retrieved),
            QDMI_SUCCESS);
  EXPECT_EQ(submit(retrieved), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(happened("submit 2"), 0U);
  std::string program;
  ASSERT_EQ(readProgram(retrieved, program), QDMI_SUCCESS);
  EXPECT_EQ(program, "kept");
}

// A failed PROGRAMFORMAT query of a retrieved Job is returned unchanged. The
// Driver never falls through to PROGRAM, which could hold a batch's device
// handles.
TEST_F(JobSubmit, RetrievedJobReturnsAFailedFormatQueryUnchanged) {
  const QDMI_Job original = create(child(0));
  ASSERT_EQ(setFormat(original, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(original, "kept"), QDMI_SUCCESS);
  QDMI_Job retrieved = nullptr;
  ASSERT_EQ(api().sessionRetrieveJobById(child(0), "1", &retrieved),
            QDMI_SUCCESS);
  mc_.inject(MC_OP_QUERY_JOB_PROPERTY, QDMI_DEVICE_JOB_PROPERTY_PROGRAMFORMAT,
             0, 1, QDMI_ERROR_PERMISSIONDENIED);
  // Any PROGRAM query would now answer FATAL, so FATAL means a fall-through.
  mc_.inject(MC_OP_QUERY_JOB_PROPERTY, QDMI_DEVICE_JOB_PROPERTY_PROGRAM, 0, 1,
             QDMI_ERROR_FATAL);
  std::string program;
  EXPECT_EQ(readProgram(retrieved, program), QDMI_ERROR_PERMISSIONDENIED);
}
#endif

} // namespace
} // namespace mqss::qdmi_driver::testing
