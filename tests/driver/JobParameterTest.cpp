/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// QDMI_job_set_parameter: checks 1-5 (see jobSetParameter in Jobs.cpp), the
// PROGRAMFORMAT and PROGRAM cases that do not involve a batch list, and empty
// programs.

#include "JobTestSupport.h"

#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <string>

namespace mqss::qdmi_driver::testing {
namespace {

using JobParameter = JobTest;

TEST_F(JobParameter, NullOrUnknownJobIsInvalidArgument) {
  EXPECT_EQ(setProgram(nullptr, "x"), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(setFormat(nullptr, QDMI_PROGRAM_FORMAT_QASM2),
            QDMI_ERROR_INVALIDARGUMENT);
}

TEST_F(JobParameter, NullValueIsForwardedAsAProbeAndChangesNothing) {
  const QDMI_Job job = create(child(0));
  ASSERT_EQ(setProgram(job, "pending"), QDMI_SUCCESS);
  EXPECT_EQ(
      api().jobSetParameter(job, QDMI_JOB_PARAMETER_PROGRAMFORMAT, 0, nullptr),
      QDMI_SUCCESS);
  EXPECT_EQ(api().jobSetParameter(job, QDMI_JOB_PARAMETER_PROGRAM, 0, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(api().jobSetParameter(job, QDMI_JOB_PARAMETER_CUSTOM1, 0, nullptr),
            QDMI_ERROR_NOTSUPPORTED); // the device's answer
  EXPECT_TRUE(eventsStartingWith(events(), "format_set").empty());
  EXPECT_TRUE(eventsStartingWith(events(), "program_set").empty());
  // The pending program survived the probes: the first format forwards it.
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  std::string program;
  ASSERT_EQ(readProgram(job, program), QDMI_SUCCESS);
  EXPECT_EQ(program, "pending");
}

TEST_F(JobParameter, ProgramFormatOfTheWrongSizeIsRejectedUnforwarded) {
  const QDMI_Job job = create(parent());
  const QDMI_Program_Format format = QDMI_PROGRAM_FORMAT_QASM3;
  EXPECT_EQ(api().jobSetParameter(job, QDMI_JOB_PARAMETER_PROGRAMFORMAT,
                                  sizeof(format) + 1, &format),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(
      api().jobSetParameter(job, QDMI_JOB_PARAMETER_PROGRAMFORMAT, 1, &format),
      QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_TRUE(eventsStartingWith(events(), "format_set").empty());
}

// PROGRAMFORMAT = f (not BATCHJOB) with no format recorded and a pending
// program: the program is forwarded and cleared, so no later format change
// can reuse it.
TEST_F(JobParameter, PendingProgramIsForwardedOnceWithTheFirstFormat) {
  const QDMI_Job job = create(child(0));
  ASSERT_EQ(setProgram(job, "first"), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(job, "second"), QDMI_SUCCESS); // replaces the pending
  EXPECT_TRUE(eventsStartingWith(events(), "program_set").empty());
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM3), QDMI_SUCCESS);
  EXPECT_TRUE(before("format_set 1 1", "program_set 1"));
  std::string program;
  ASSERT_EQ(readProgram(job, program), QDMI_SUCCESS); // forwarded now
  EXPECT_EQ(program, "second");
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  EXPECT_EQ(happened("program_set 1"), 1U);
}

// The device accepts the format and then rejects the pending program.
// Its status is returned, the program is dropped, and the format stays.
TEST_F(JobParameter, RejectedPendingProgramIsDroppedAndTheFormatStays) {
  const QDMI_Job job = create(child(1));
  ASSERT_EQ(setProgram(job, ""), QDMI_SUCCESS); // empty, still held
  EXPECT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2),
            QDMI_ERROR_INVALIDARGUMENT); // the device rejects an empty program
  EXPECT_EQ(happened("format_set 1 0"), 1U);
  QDMI_Program_Format format = QDMI_PROGRAM_FORMAT_MAX;
  EXPECT_EQ(api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAMFORMAT,
                                   sizeof(format), &format, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(format, QDMI_PROGRAM_FORMAT_QASM2);
  std::string program;
  EXPECT_EQ(readProgram(job, program), QDMI_ERROR_BADSTATE); // device has none
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM3), QDMI_SUCCESS);
  EXPECT_TRUE(eventsStartingWith(events(), "program_set").empty());
}

TEST_F(JobParameter, InjectedProgramFailureOnThePendingForwardIsReturned) {
  mc_.inject(MC_OP_SET_PROGRAM, kMulticoreAnyDetail, 0, 1,
             QDMI_ERROR_PERMISSIONDENIED);
  const QDMI_Job job = create(child(0));
  ASSERT_EQ(setProgram(job, "x"), QDMI_SUCCESS);
  EXPECT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2),
            QDMI_ERROR_PERMISSIONDENIED);
  std::string program;
  EXPECT_EQ(readProgram(job, program), QDMI_ERROR_BADSTATE);
}

TEST_F(JobParameter, FailedFormatLeavesTheRecordUnchanged) {
  const QDMI_Job job = create(parent());
  ASSERT_EQ(setProgram(job, "held"), QDMI_SUCCESS);
  const auto unknown = static_cast<QDMI_Program_Format>(42);
  EXPECT_EQ(setFormat(job, unknown), QDMI_ERROR_NOTSUPPORTED); // the device's
  EXPECT_TRUE(eventsStartingWith(events(), "program_set").empty());
  // Still pending: the next accepted format forwards it, once.
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  EXPECT_EQ(happened("program_set 1"), 1U);
  std::string program;
  ASSERT_EQ(readProgram(job, program), QDMI_SUCCESS);
  EXPECT_EQ(program, "held");
}

TEST_F(JobParameter, FormatWithoutAPendingProgramIsForwardedAlone) {
  const QDMI_Job job = create(parent());
  EXPECT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM3), QDMI_SUCCESS);
  EXPECT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QIRBASESTRING), QDMI_SUCCESS);
  EXPECT_EQ(happened("format_set 1 1"), 1U);
  EXPECT_EQ(happened("format_set 1 2"), 1U);
  EXPECT_TRUE(eventsStartingWith(events(), "program_set").empty());
}

TEST_F(JobParameter, ProgramUnderAFormatIsForwardedAndNothingIsHeld) {
  const QDMI_Job job = create(child(0));
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(job, "OPENQASM 2.0;"), QDMI_SUCCESS);
  EXPECT_EQ(happened("program_set 1"), 1U);
}

// Empty programs are the device's to judge: forwarded as a non-null value of
// size zero, so the device rejects them instead of reading a probe.
TEST_F(JobParameter, EmptyProgramUnderAFormatReachesTheDevice) {
  const QDMI_Job job = create(child(0));
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  EXPECT_EQ(setProgram(job, ""), QDMI_ERROR_INVALIDARGUMENT);
}

TEST_F(JobParameter, OtherParametersAreForwarded) {
  const QDMI_Job job = create(child(1));
  const std::size_t shots = 3;
  EXPECT_EQ(api().jobSetParameter(job, QDMI_JOB_PARAMETER_SHOTSNUM,
                                  sizeof(shots), &shots),
            QDMI_SUCCESS);
  std::size_t read = 0;
  EXPECT_EQ(api().jobQueryProperty(job, QDMI_JOB_PROPERTY_SHOTSNUM,
                                   sizeof(read), &read, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(read, shots);
  EXPECT_EQ(api().jobSetParameter(job, QDMI_JOB_PARAMETER_CUSTOM2, 2, "x"),
            QDMI_ERROR_NOTSUPPORTED);
}

// Recording BATCHJOB needs no batch list; BatchListTest covers the list.
TEST_F(JobParameter, BatchFormatIsRecordedWithoutAList) {
  const QDMI_Job job = create(parent());
  EXPECT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  EXPECT_EQ(happened("format_set 1 9"), 1U);
  std::vector<QDMI_Job> members;
  EXPECT_EQ(readBatch(job, members), QDMI_ERROR_BADSTATE);
}

#if MQSS_TEST_HAS_REATTACHMENT
TEST_F(JobParameter, RetrievedJobRejectsEverySetter) {
  static_cast<void>(create(parent()));
  QDMI_Job retrieved = nullptr;
  ASSERT_EQ(api().sessionRetrieveJobById(parent(), "1", &retrieved),
            QDMI_SUCCESS);
  EXPECT_EQ(setFormat(retrieved, QDMI_PROGRAM_FORMAT_QASM2),
            QDMI_ERROR_BADSTATE);
  EXPECT_EQ(setProgram(retrieved, "x"), QDMI_ERROR_BADSTATE);
  const std::size_t shots = 1;
  EXPECT_EQ(api().jobSetParameter(retrieved, QDMI_JOB_PARAMETER_SHOTSNUM,
                                  sizeof(shots), &shots),
            QDMI_ERROR_BADSTATE);
  EXPECT_TRUE(eventsStartingWith(events(), "format_set").empty());
}
#endif

} // namespace
} // namespace mqss::qdmi_driver::testing
