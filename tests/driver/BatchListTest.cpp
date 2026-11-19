/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Forwarding a batch list (the batch-list checks and forwarding steps in
// Batch.cpp), setting PROGRAMFORMAT to and from BATCHJOB, batch-list
// read-back, and deferred device-Job free.

#include "JobTestSupport.h"

#include <array>
#include <cstddef>
#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <stdexcept>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

using BatchList = JobTest;

TEST_F(BatchList, ChildJobsReachTheDeviceAsTheirDeviceJobsAtSet) {
  const QDMI_Job a = create(child(0));
  const QDMI_Job b = create(child(1));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {a, b}), QDMI_SUCCESS);
  EXPECT_EQ(mc_.batches(), (std::vector<AcceptedBatch>{
                               {.owner = deviceJob(batch),
                                .members = {deviceJob(a), deviceJob(b)}}}));
  std::vector<QDMI_Job> members;
  ASSERT_EQ(readBatch(batch, members), QDMI_SUCCESS);
  EXPECT_EQ(members, (std::vector<QDMI_Job>{a, b})); // the client handles
}

// Each rejected list: INVALIDARGUMENT, and the device never saw it.
class BatchListRejects : public JobTest {
protected:
  BatchListRejects() : batch_(create(parent())) {
    if (setFormat(batch_, QDMI_PROGRAM_FORMAT_BATCHJOB) != QDMI_SUCCESS) {
      throw std::runtime_error("PROGRAMFORMAT failed");
    }
  }
  void expectRejected(int status) const {
    EXPECT_EQ(status, QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(happened("program_set " + std::to_string(deviceJob(batch_))), 0U);
    EXPECT_TRUE(mc_.batches().empty());
    std::vector<QDMI_Job> members;
    EXPECT_EQ(readBatch(batch_, members), QDMI_ERROR_BADSTATE);
  }
  QDMI_Job batch_;
};

TEST_F(BatchListRejects, UnknownPointer) {
  int notAJob = 0;
  expectRejected(setBatch(batch_, {reinterpret_cast<QDMI_Job>(&notAJob)}));
  EXPECT_EQ(notAJob, 0);
}

TEST_F(BatchListRejects, FreedJob) {
  const QDMI_Job freedJob = create(child(0));
  free(freedJob);
  expectRejected(setBatch(batch_, {freedJob}));
}

TEST_F(BatchListRejects, JobOfAnotherClientSession) {
  ClientSession other(api());
  ASSERT_EQ(other.init(), QDMI_SUCCESS);
  QDMI_Job foreign = nullptr;
  ASSERT_EQ(api().deviceCreateJob(other.devices().at(1), &foreign),
            QDMI_SUCCESS);
  expectRejected(setBatch(batch_, {foreign}));
}

TEST_F(BatchListRejects, SizeNotAMultipleOfTheHandleSize) {
  const QDMI_Job member = create(child(0));
  const std::array<QDMI_Job, 2> handles{member, member};
  expectRejected(api().jobSetParameter(batch_, QDMI_JOB_PARAMETER_PROGRAM,
                                       sizeof(QDMI_Job) + 1, handles.data()));
}

TEST_F(BatchListRejects, NestedBatch) {
  const QDMI_Job inner = create(parent());
  ASSERT_EQ(setFormat(inner, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  expectRejected(setBatch(batch_, {inner}));
}

TEST_F(BatchListRejects, BatchListingItself) {
  expectRejected(setBatch(batch_, {batch_}));
}

// A batch on a Child Device may list only that child's Jobs.
TEST_F(BatchListRejects, JobOfASiblingChild) {
  const QDMI_Job onChild = create(child(0));
  ASSERT_EQ(setFormat(onChild, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  const QDMI_Job sibling = create(child(1));
  EXPECT_EQ(setBatch(onChild, {sibling}), QDMI_ERROR_INVALIDARGUMENT);
  const QDMI_Job own = create(child(0));
  EXPECT_EQ(setBatch(onChild, {own}), QDMI_SUCCESS);
}

class BatchListTwoParents : public JobTest {
protected:
  BatchListTwoParents()
      : JobTest(configLine(MQSS_TEST_MULTICORE_PATH, "MC") +
                configLine(MQSS_TEST_MULTICORE_PATH, "MC")) {}
};

TEST_F(BatchListTwoParents, JobOfAnotherParentIsRejected) {
  ASSERT_EQ(devices_.size(), 6U);
  const QDMI_Job batch = create(device(0));
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  const QDMI_Job otherChild = create(device(4)); // the second mc's core 0
  const QDMI_Job otherParent = create(device(3));
  EXPECT_EQ(setBatch(batch, {otherChild}), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(setBatch(batch, {otherParent}), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_TRUE(mc_.batches().empty());
}

TEST_F(BatchList, ParentOwnAndDuplicateJobsArePassedThrough) {
  const QDMI_Job own = create(parent());
  const QDMI_Job twice = create(child(0));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {own, twice, twice}), QDMI_SUCCESS);
  EXPECT_EQ(
      mc_.batches(),
      (std::vector<AcceptedBatch>{
          {.owner = deviceJob(batch),
           .members = {deviceJob(own), deviceJob(twice), deviceJob(twice)}}}));
}

TEST_F(BatchList, EmptyListReachesTheDeviceAsAnEmptyProgram) {
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  // Non-null with size zero: a conforming device rejects it (a null value
  // would have been a probe, which the fixture answers with SUCCESS).
  EXPECT_EQ(setBatch(batch, {}), QDMI_ERROR_INVALIDARGUMENT);
  std::vector<QDMI_Job> members;
  EXPECT_EQ(readBatch(batch, members), QDMI_ERROR_BADSTATE);
  mc_.setAcceptEmptyBatch(true);
  ASSERT_EQ(setBatch(batch, {}), QDMI_SUCCESS);
  EXPECT_EQ(mc_.batches(), (std::vector<AcceptedBatch>{
                               {.owner = deviceJob(batch), .members = {}}}));
  ASSERT_EQ(readBatch(batch, members), QDMI_SUCCESS);
  EXPECT_TRUE(members.empty());
}

TEST_F(BatchList, EmptyPendingListIsForwardedWithTheFormat) {
  const QDMI_Job rejected = create(parent());
  ASSERT_EQ(setBatch(rejected, {}), QDMI_SUCCESS); // pending, unchecked
  EXPECT_EQ(setFormat(rejected, QDMI_PROGRAM_FORMAT_BATCHJOB),
            QDMI_ERROR_INVALIDARGUMENT); // the device's code
  QDMI_Program_Format format = QDMI_PROGRAM_FORMAT_MAX;
  ASSERT_EQ(readFormat(rejected, format), QDMI_SUCCESS);
  EXPECT_EQ(format, QDMI_PROGRAM_FORMAT_BATCHJOB);

  mc_.setAcceptEmptyBatch(true);
  const QDMI_Job accepted = create(parent());
  ASSERT_EQ(setBatch(accepted, {}), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(accepted, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  EXPECT_EQ(mc_.batches(), (std::vector<AcceptedBatch>{
                               {.owner = deviceJob(accepted), .members = {}}}));
}

TEST_F(BatchList, DeviceRejectionRecordsAndPinsNothing) {
  const QDMI_Job member = create(child(0));
  const int memberId = deviceJob(member);
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  mc_.inject(MC_OP_SET_PROGRAM, kMulticoreAnyDetail, kMulticoreTargetParent, 1,
             QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(setBatch(batch, {member}), QDMI_ERROR_PERMISSIONDENIED);
  std::vector<QDMI_Job> members;
  EXPECT_EQ(readBatch(batch, members), QDMI_ERROR_BADSTATE);
  free(member); // not pinned: freed at once
  EXPECT_EQ(freed(memberId), 1U);
}

// PROGRAMFORMAT = BATCHJOB with no format recorded and a pending list.
TEST_F(BatchList, UnsetToBatchChecksAndForwardsThePendingList) {
  const QDMI_Job member = create(child(1));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setBatch(batch, {member}), QDMI_SUCCESS);
  EXPECT_TRUE(mc_.batches().empty()); // held, not forwarded
  std::vector<QDMI_Job> members;
  ASSERT_EQ(readBatch(batch, members), QDMI_SUCCESS); // the pending bytes
  EXPECT_EQ(members, (std::vector<QDMI_Job>{member}));
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  const std::string id = std::to_string(deviceJob(batch));
  EXPECT_TRUE(before("format_set " + id + " 9", "program_set " + id));
  EXPECT_EQ(mc_.batches(),
            (std::vector<AcceptedBatch>{
                {.owner = deviceJob(batch), .members = {deviceJob(member)}}}));
  ASSERT_EQ(readBatch(batch, members), QDMI_SUCCESS);
  EXPECT_EQ(members, (std::vector<QDMI_Job>{member}));
}

// The pending list fails a check: BATCHJOB stays recorded, the pending
// list is dropped, and the device never sees a PROGRAM.
TEST_F(BatchList, RejectedPendingListIsDroppedAndBatchStays) {
  int notAJob = 0;
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setBatch(batch, {reinterpret_cast<QDMI_Job>(&notAJob)}),
            QDMI_SUCCESS);
  EXPECT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB),
            QDMI_ERROR_INVALIDARGUMENT);
  const std::string id = std::to_string(deviceJob(batch));
  EXPECT_EQ(happened("format_set " + id + " 9"), 1U);
  EXPECT_EQ(happened("program_set " + id), 0U);
  QDMI_Program_Format format = QDMI_PROGRAM_FORMAT_MAX;
  ASSERT_EQ(readFormat(batch, format), QDMI_SUCCESS);
  EXPECT_EQ(format, QDMI_PROGRAM_FORMAT_BATCHJOB);
  std::vector<QDMI_Job> members;
  EXPECT_EQ(readBatch(batch, members), QDMI_ERROR_BADSTATE);
}

// PROGRAMFORMAT = BATCHJOB with BATCHJOB recorded.
TEST_F(BatchList, BatchToBatchKeepsTheList) {
  const QDMI_Job member = create(child(0));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {member}), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  std::vector<QDMI_Job> members;
  ASSERT_EQ(readBatch(batch, members), QDMI_SUCCESS);
  EXPECT_EQ(members, (std::vector<QDMI_Job>{member}));
}

// PROGRAMFORMAT = BATCHJOB with another format recorded.
TEST_F(BatchList, NonBatchToBatchHasNoList) {
  const QDMI_Job job = create(parent());
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(job, "OPENQASM 2.0;"), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(job, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  std::vector<QDMI_Job> members;
  EXPECT_EQ(readBatch(job, members), QDMI_ERROR_BADSTATE);
}

// PROGRAMFORMAT = another format with BATCHJOB recorded.
TEST_F(BatchList, BatchToNonBatchDiscardsTheList) {
  const QDMI_Job member = create(child(0));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {member}), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  std::string program;
  // Forwarded now; the fixture holds no non-batch program for it.
  EXPECT_EQ(readProgram(batch, program), QDMI_ERROR_BADSTATE);
}

TEST_F(BatchList, ReplacementReplacesTheList) {
  const QDMI_Job first = create(child(0));
  const QDMI_Job second = create(child(1));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {first}), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {second}), QDMI_SUCCESS);
  std::vector<QDMI_Job> members;
  ASSERT_EQ(readBatch(batch, members), QDMI_SUCCESS);
  EXPECT_EQ(members, (std::vector<QDMI_Job>{second}));
  EXPECT_EQ(mc_.batches().size(), 2U);
}

TEST_F(BatchList, ReadBackFollowsQdmiQueryRules) {
  const QDMI_Job a = create(child(0));
  const QDMI_Job b = create(child(1));
  const QDMI_Job batch = create(parent());
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {a, b}), QDMI_SUCCESS);
  std::size_t bytes = 0;
  ASSERT_EQ(api().jobQueryProperty(batch, QDMI_JOB_PROPERTY_PROGRAM, 0, nullptr,
                                   &bytes),
            QDMI_SUCCESS);
  EXPECT_EQ(bytes, 2 * sizeof(QDMI_Job));
  std::array<QDMI_Job, 1> tooSmall{};
  EXPECT_EQ(api().jobQueryProperty(batch, QDMI_JOB_PROPERTY_PROGRAM,
                                   sizeof(tooSmall), tooSmall.data(), nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  std::array<QDMI_Job, 2> exact{};
  ASSERT_EQ(api().jobQueryProperty(batch, QDMI_JOB_PROPERTY_PROGRAM,
                                   sizeof(exact), exact.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(exact, (std::array<QDMI_Job, 2>{a, b}));
}

TEST_F(BatchList, FreeingAPinnedMemberDefersItsDeviceJob) {
  const QDMI_Job member = create(child(0));
  const QDMI_Job batch = create(parent());
  const int memberId = deviceJob(member);
  const int batchId = deviceJob(batch);
  ASSERT_EQ(setFormat(batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setBatch(batch, {member}), QDMI_SUCCESS);
  free(member);
  EXPECT_EQ(freed(memberId), 0U);
  EXPECT_EQ(setProgram(member, "x"), QDMI_ERROR_INVALIDARGUMENT); // gone
  free(batch);
  EXPECT_TRUE(freedBefore(batchId, memberId));
  expectOrderlyFrees({memberId, batchId});
}

} // namespace
} // namespace mqss::qdmi_driver::testing
