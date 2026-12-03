/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// End to end: submitJob's placement over the real mqss-qdmi-driver v1.3.3 and
// the multicore test device library -- Parent Device "mc", Child Devices
// "mc-core-0" and "mc-core-1". Device Job ids count from 1 after each reset,
// and the fixture's event log shows which device Jobs were created,
// submitted and freed. Built only when MQSS_SUBMITTER_BUILD_DRIVER is on.

#include "fixtures/InstrumentedScenarioControl.h"
#include "fixtures/MulticoreEndToEnd.h"

#include <chrono>
#include <expected>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Capability.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <mqss/submitter/Placement.h>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace std::chrono_literals;
using mqss::submitter::Capability;
using mqss::submitter::Client;
using mqss::submitter::Counts;
using mqss::submitter::Device;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::JobStatus;
using mqss::submitter::Placement;
using mqss::submitter::Workflow;
using mqss::submitter::testing::fixtures::countOf;
using mqss::submitter::testing::fixtures::InstrumentedScenario;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::kQdmiErrorFatal;
using mqss::submitter::testing::fixtures::kQdmiErrorInvalidArgument;
using mqss::submitter::testing::fixtures::kQdmiErrorNotSupported;
using mqss::submitter::testing::fixtures::kQdmiErrorPermissionDenied;
using mqss::submitter::testing::fixtures::kQdmiProgramFormatBatchJob;
using mqss::submitter::testing::fixtures::MulticoreFixture;
using mqss::submitter::testing::fixtures::qasm2;
using mqss::submitter::testing::fixtures::qasm2Request;
using mqss::submitter::testing::fixtures::ScopedDriverConfig;
using mqss::submitter::testing::fixtures::ScopedInstrumentedScenario;

constexpr int kNoSuchJob = -2; // jobCore() of a device Job never created
constexpr int kCore0 = 0;
constexpr int kCore1 = 1;

class JobPlacementEndToEnd : public testing::Test {
protected:
  void SetUp() override { ASSERT_TRUE(fixture_.loaded()); }

  std::expected<Device, Error> open(const char *name) {
    return client_.openDevice(MQSS_TEST_E2E_DRIVER_PATH, name, {}, {});
  }

  // The parent's BATCHJOB format is refused once, so ChildBatch fails.
  void refuseBatchFormatOnce(int status) const {
    fixture_.inject(MC_OP_SET_FORMAT, kQdmiProgramFormatBatchJob,
                    kMulticoreTargetParent, 1, status);
  }

  static std::vector<Device> childrenOf(const Device &parent) {
    auto children = parent.children();
    EXPECT_TRUE(children.has_value()) << children.error().message();
    return children.has_value() ? std::move(*children) : std::vector<Device>{};
  }

  MulticoreFixture fixture_{MQSS_TEST_E2E_MULTICORE_PATH};
  ScopedDriverConfig config_{MQSS_TEST_E2E_MULTICORE_PATH};
  Client client_;
};

// --- the chain ---

TEST_F(JobPlacementEndToEnd, AutoOnTheParentRunsChildBatchOnTheFirstCore) {
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto job = parent->submitJob(qasm2Request(7));

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildBatch);
  EXPECT_EQ(fixture_.jobCore(1), kMulticoreTargetParent); // the batch Job
  EXPECT_EQ(fixture_.jobCore(2), kCore0);                 // the member Job
  EXPECT_EQ(fixture_.jobCore(3), kNoSuchJob);
  const auto events = fixture_.events();
  EXPECT_EQ(countOf(events, "submit 1"), 1U);
  EXPECT_EQ(countOf(events, "submit 2"), 0U);
  const auto status = job->wait(5s);
  ASSERT_TRUE(status.has_value()) << status.error().message();
  EXPECT_EQ(*status, JobStatus::Done);
  const auto counts = job->counts();
  ASSERT_TRUE(counts.has_value()) << counts.error().message();
  EXPECT_EQ(*counts, (Counts{{"0", 7}}));
  const auto shots = job->numShots();
  ASSERT_TRUE(shots.has_value()) << shots.error().message();
  EXPECT_EQ(*shots, 7U);
}

TEST_F(JobPlacementEndToEnd, ARefusedBatchFormatFallsBackToChildStandalone) {
  refuseBatchFormatOnce(kQdmiErrorNotSupported);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto job = parent->submitJob(qasm2Request(3));

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildStandalone);
  const auto events = fixture_.events();
  EXPECT_EQ(countOf(events, "job_free 1"), 1U); // the refused batch Job
  EXPECT_EQ(fixture_.jobCore(2), kCore0);
  EXPECT_EQ(countOf(events, "submit 2"), 1U);
}

TEST_F(JobPlacementEndToEnd, BothChildWorkflowsRefusedFallBackToStandalone) {
  refuseBatchFormatOnce(kQdmiErrorNotSupported);
  fixture_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kCore0, 1,
                  kQdmiErrorNotSupported);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto job = parent->submitJob(qasm2Request(3));

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::Standalone);
  EXPECT_EQ(fixture_.jobCore(3), kMulticoreTargetParent);
  const auto events = fixture_.events();
  EXPECT_EQ(countOf(events, "submit 2"), 0U);
  EXPECT_EQ(countOf(events, "submit 3"), 1U);
}

TEST_F(JobPlacementEndToEnd, OnAChildRunsOnThatChild) {
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  const auto children = childrenOf(*parent);
  ASSERT_EQ(children.size(), 2U);

  auto job = parent->submitJob(qasm2Request(2), Placement::On(children.at(1)));

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildBatch);
  EXPECT_EQ(fixture_.jobCore(2), kCore1);
}

TEST_F(JobPlacementEndToEnd, APlacementOutlivesItsChildAndSurvivesCopyAndMove) {
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  std::optional<Placement> kept;
  {
    const auto children = childrenOf(*parent);
    ASSERT_EQ(children.size(), 2U);
    kept.emplace(Placement::On(children.at(1)));
  } // the Child Device handles are gone

  const Placement copy = *kept;
  auto first = parent->submitJob(qasm2Request(1), copy);
  ASSERT_TRUE(first.has_value()) << first.error().message();
  EXPECT_EQ(fixture_.jobCore(2), kCore1);

  const Placement moved = std::move(*kept);
  auto second = parent->submitJob(qasm2Request(1), moved);
  ASSERT_TRUE(second.has_value()) << second.error().message();
  EXPECT_EQ(fixture_.jobCore(4), kCore1);
}

TEST_F(JobPlacementEndToEnd,
       OnTheParentOrASiblingIsInvalidArgumentWithoutCalls) {
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto core0 = open("mc-core-0");
  ASSERT_TRUE(core0.has_value()) << core0.error().message();
  auto core1 = open("mc-core-1");
  ASSERT_TRUE(core1.has_value()) << core1.error().message();
  const auto before = fixture_.events().size();

  const auto onItself =
      parent->submitJob(qasm2Request(1), Placement::On(*parent));
  ASSERT_FALSE(onItself.has_value());
  EXPECT_EQ(onItself.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(onItself.error().message().find("mc is not a Child Device of mc"),
            std::string::npos)
      << onItself.error().message();

  const auto onSibling =
      core0->submitJob(qasm2Request(1), Placement::On(*core1));
  ASSERT_FALSE(onSibling.has_value());
  EXPECT_EQ(onSibling.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(onSibling.error().message().find(
                "mc-core-1 is not a Child Device of mc-core-0"),
            std::string::npos)
      << onSibling.error().message();

  EXPECT_EQ(fixture_.events().size(), before);
}

TEST_F(JobPlacementEndToEnd, OnAnotherDriversDeviceIsInvalidArgument) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto other = client_.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(other.has_value()) << other.error().message();
  const auto before = fixture_.events().size();

  const auto job = parent->submitJob(qasm2Request(1), Placement::On(*other));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(job.error().message().find("belongs to a different Driver than mc"),
            std::string::npos)
      << job.error().message();
  EXPECT_EQ(fixture_.events().size(), before);
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 0);
}

TEST_F(JobPlacementEndToEnd,
       OnAnotherDriverWithAnUnusableChildListIncludesTheDiscoveryError) {
  using mqss::submitter::testing::fixtures::scenarioWithDevices;
  using mqss::submitter::testing::fixtures::setChildren;
  auto scenario = scenarioWithDevices("1.3.3", {"Parent", "Child"});
  setChildren(scenario, 0, {1});
  scenario.children.at(0).firstCallStatus = kQdmiErrorPermissionDenied;
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  auto parent = client_.openDevice(kInstrumentedDriverPath, "Parent", {}, {});
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto other = open("mc-core-0");
  ASSERT_TRUE(other.has_value()) << other.error().message();
  const auto children = parent->children();
  ASSERT_FALSE(children.has_value());
  const auto before = fixture_.events();

  const auto job = parent->submitJob(qasm2Request(1), Placement::On(*other));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(job.error().message().find("different Driver"), std::string::npos);
  EXPECT_NE(job.error().message().find(children.error().message()),
            std::string::npos)
      << job.error().message();
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 0);
  EXPECT_EQ(fixture_.events(), before);
}

TEST_F(JobPlacementEndToEnd, SelfMakesOneAttemptAndReturnsItsErrorUnchanged) {
  fixture_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kMulticoreTargetParent, 1,
                  kQdmiErrorNotSupported);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  const auto job = parent->submitJob(qasm2Request(1), Placement::Self());

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::NotSupported);
  EXPECT_EQ(job.error().message(), "job submit");
  EXPECT_EQ(fixture_.jobCore(1), kMulticoreTargetParent);
  EXPECT_EQ(fixture_.jobCore(2), kNoSuchJob);
}

TEST_F(JobPlacementEndToEnd, AutoOnAChildlessDeviceMakesOneAttempt) {
  fixture_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kCore0, 1,
                  kQdmiErrorNotSupported);
  auto core0 = open("mc-core-0");
  ASSERT_TRUE(core0.has_value()) << core0.error().message();

  const auto job = core0->submitJob(qasm2Request(1));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::NotSupported);
  EXPECT_EQ(job.error().message(), "job submit");
  EXPECT_EQ(fixture_.jobCore(2), kNoSuchJob);
}

TEST_F(JobPlacementEndToEnd, EveryWorkflowRefusedNamesEachWorkflowAndStage) {
  refuseBatchFormatOnce(kQdmiErrorInvalidArgument);
  fixture_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kCore0, 1,
                  kQdmiErrorNotSupported);
  fixture_.setParentBatchOnly(true);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  const auto job = parent->submitJob(qasm2Request(1));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(job.error().message(),
            "every placement failed: ChildBatch on mc (batch) / mc-core-0 "
            "(member): set batch format: payload format; ChildStandalone on "
            "mc-core-0: submit: job submit; Standalone on mc: set payload: "
            "payload format");
  EXPECT_EQ(fixture_.liveJobs(), 0U);
}

// --- the cache ---

TEST_F(JobPlacementEndToEnd, ANotSupportedBatchFormatIsRemembered) {
  refuseBatchFormatOnce(kQdmiErrorNotSupported);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto first = parent->submitJob(qasm2Request(1)); // jobs 1 (refused), 2
  ASSERT_TRUE(first.has_value()) << first.error().message();

  auto second = parent->submitJob(qasm2Request(1));

  ASSERT_TRUE(second.has_value()) << second.error().message();
  EXPECT_EQ(second->workflow(), Workflow::ChildStandalone);
  EXPECT_EQ(fixture_.jobCore(3), kCore0); // no parent Job was created first
  EXPECT_EQ(fixture_.jobCore(4), kNoSuchJob);
  EXPECT_FALSE(parent->supports(Capability::BatchJobs));
  EXPECT_EQ(fixture_.jobCore(4), kNoSuchJob);
}

TEST_F(JobPlacementEndToEnd, AnInvalidArgumentBatchFormatIsRemembered) {
  refuseBatchFormatOnce(kQdmiErrorInvalidArgument);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto first = parent->submitJob(qasm2Request(1)); // jobs 1 (refused), 2
  ASSERT_TRUE(first.has_value()) << first.error().message();
  fixture_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kCore0, 1,
                  kQdmiErrorNotSupported);
  fixture_.setParentBatchOnly(true);

  const auto second = parent->submitJob(qasm2Request(1));

  ASSERT_FALSE(second.has_value());
  EXPECT_EQ(second.error().code(), ErrorCode::NotSupported);
  EXPECT_EQ(second.error().message(),
            "every placement failed: ChildBatch on mc: skipped (Parent "
            "Device refuses batch Jobs); ChildStandalone on mc-core-0: "
            "submit: job submit; Standalone on mc: set payload: payload "
            "format");
  EXPECT_EQ(fixture_.jobCore(3), kCore0);
  EXPECT_EQ(fixture_.jobCore(4), kMulticoreTargetParent);
}

TEST_F(JobPlacementEndToEnd, AFailedParentJobCreationIsNotRemembered) {
  fixture_.inject(MC_OP_CREATE_JOB, kMulticoreAnyDetail, kMulticoreTargetParent,
                  1, kQdmiErrorFatal);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto first = parent->submitJob(qasm2Request(1));
  ASSERT_TRUE(first.has_value()) << first.error().message();
  EXPECT_EQ(first->workflow(), Workflow::ChildStandalone);
  auto second = parent->submitJob(qasm2Request(1));
  ASSERT_TRUE(second.has_value()) << second.error().message();
  EXPECT_EQ(second->workflow(), Workflow::ChildBatch);
}

TEST_F(JobPlacementEndToEnd, AFatalBatchFormatAnswerIsNotRemembered) {
  refuseBatchFormatOnce(kQdmiErrorFatal);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto first = parent->submitJob(qasm2Request(1));
  ASSERT_TRUE(first.has_value()) << first.error().message();
  EXPECT_EQ(first->workflow(), Workflow::ChildStandalone);
  auto second = parent->submitJob(qasm2Request(1));
  ASSERT_TRUE(second.has_value()) << second.error().message();
  EXPECT_EQ(second->workflow(), Workflow::ChildBatch);
}

TEST_F(JobPlacementEndToEnd, ARefusedBatchListKeepsTheFormatAnswer) {
  fixture_.inject(MC_OP_SET_PROGRAM, kMulticoreAnyDetail,
                  kMulticoreTargetParent, 1, kQdmiErrorInvalidArgument);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto job = parent->submitJob(qasm2Request(1)); // jobs 1, 2 freed; 3 runs

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildStandalone);
  EXPECT_EQ(fixture_.liveJobs(), 1U);
  EXPECT_TRUE(parent->supports(Capability::BatchJobs));
  EXPECT_EQ(fixture_.jobCore(4), kNoSuchJob);
}

TEST_F(JobPlacementEndToEnd, ARefusedBatchSubmitKeepsTheFormatAnswer) {
  fixture_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kMulticoreTargetParent, 1,
                  kQdmiErrorNotSupported);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto job = parent->submitJob(qasm2Request(1));

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildStandalone);
  EXPECT_TRUE(parent->supports(Capability::BatchJobs));
  EXPECT_EQ(fixture_.jobCore(4), kNoSuchJob);
}

TEST_F(JobPlacementEndToEnd, SupportsAfterAutoMakesNoDriverCall) {
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto job = parent->submitJob(qasm2Request(1));
  ASSERT_TRUE(job.has_value()) << job.error().message();
  const auto before = fixture_.events().size();

  EXPECT_TRUE(parent->supports(Capability::BatchJobs));

  EXPECT_EQ(fixture_.events().size(), before);
}

TEST_F(JobPlacementEndToEnd, TheAnswerIsSharedByHandlesAndAskedPerDevice) {
  auto first = open("mc");
  ASSERT_TRUE(first.has_value()) << first.error().message();
  auto second = open("mc"); // same Driver control block while `first` lives
  ASSERT_TRUE(second.has_value()) << second.error().message();

  EXPECT_TRUE(first->supports(Capability::BatchJobs));
  const auto events = fixture_.events();
  EXPECT_EQ(countOf(events, "format_set 1 9"), 1U);
  EXPECT_EQ(countOf(events, "job_free 1"), 1U);
  EXPECT_EQ(countOf(events, "submit 1"), 0U);
  EXPECT_EQ(fixture_.liveJobs(), 0U);

  EXPECT_TRUE(second->supports(Capability::BatchJobs));
  EXPECT_EQ(fixture_.jobCore(2), kNoSuchJob);

  const auto children = childrenOf(*first);
  ASSERT_FALSE(children.empty());
  EXPECT_TRUE(children.front().supports(Capability::BatchJobs));
  EXPECT_EQ(fixture_.jobCore(2), kCore0);
}

// --- an uncertain submit stops the chain ---

TEST_F(JobPlacementEndToEnd, AnAcceptedButFailedBatchSubmitStops) {
  fixture_.inject(MC_OP_SUBMIT_ACCEPTED, kMulticoreAnyDetail,
                  kMulticoreTargetParent, 1, kQdmiErrorFatal);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  const auto job = parent->submitJob(qasm2Request(1));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::Fatal);
  EXPECT_EQ(job.error().message(),
            "every placement failed: ChildBatch on mc (batch) / mc-core-0 "
            "(member): submit: job submit");
  EXPECT_EQ(countOf(fixture_.events(), "submit 1"), 1U);
  EXPECT_EQ(fixture_.jobCore(3), kNoSuchJob);
  EXPECT_EQ(fixture_.liveJobs(), 0U);
}

TEST_F(JobPlacementEndToEnd, AnAcceptedButFailedChildSubmitStops) {
  refuseBatchFormatOnce(kQdmiErrorNotSupported);
  fixture_.inject(MC_OP_SUBMIT_ACCEPTED, kMulticoreAnyDetail, kCore0, 1,
                  kQdmiErrorFatal);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  const auto job = parent->submitJob(qasm2Request(1));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::Fatal);
  EXPECT_EQ(job.error().message(),
            "every placement failed: ChildBatch on mc (batch) / mc-core-0 "
            "(member): set batch format: payload format; ChildStandalone on "
            "mc-core-0: submit: job submit");
  EXPECT_EQ(countOf(fixture_.events(), "submit 2"), 1U);
  EXPECT_EQ(fixture_.jobCore(3), kNoSuchJob);
}

TEST_F(JobPlacementEndToEnd, AnAcceptedButFailedStandaloneSubmitStops) {
  refuseBatchFormatOnce(kQdmiErrorNotSupported);
  fixture_.inject(MC_OP_SUBMIT, kMulticoreAnyDetail, kCore0, 1,
                  kQdmiErrorNotSupported);
  fixture_.inject(MC_OP_SUBMIT_ACCEPTED, kMulticoreAnyDetail,
                  kMulticoreTargetParent, 1, kQdmiErrorFatal);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  const auto job = parent->submitJob(qasm2Request(1));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::Fatal);
  EXPECT_EQ(job.error().message(),
            "every placement failed: ChildBatch on mc (batch) / mc-core-0 "
            "(member): set batch format: payload format; ChildStandalone on "
            "mc-core-0: submit: job submit; Standalone on mc: submit: job "
            "submit");
  EXPECT_EQ(countOf(fixture_.events(), "submit 3"), 1U);
}

TEST_F(JobPlacementEndToEnd, APermissionDeniedSubmitStopsTheChain) {
  refuseBatchFormatOnce(kQdmiErrorNotSupported);
  fixture_.setBatchOnly(true); // a child's own submit: PERMISSIONDENIED
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  const auto job = parent->submitJob(qasm2Request(1));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::PermissionDenied);
  EXPECT_EQ(fixture_.jobCore(3), kNoSuchJob);
  EXPECT_EQ(fixture_.liveJobs(), 0U);
}

// --- routing of a ChildBatch Job ---

TEST_F(JobPlacementEndToEnd, WaitTimeoutAndCancelReachTheBatchJob) {
  fixture_.holdBatches(true);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto job = parent->submitJob(qasm2Request(1));
  ASSERT_TRUE(job.has_value()) << job.error().message();
  ASSERT_EQ(job->workflow(), Workflow::ChildBatch);

  const auto timedOut = job->wait(1s);
  ASSERT_FALSE(timedOut.has_value());
  EXPECT_EQ(timedOut.error().code(), ErrorCode::Timeout);
  const auto canceled = job->cancel();
  EXPECT_TRUE(canceled.has_value()) << canceled.error().message();
  EXPECT_EQ(countOf(fixture_.events(), "cancel 1"), 1U);
  const auto status = job->status();
  ASSERT_TRUE(status.has_value()) << status.error().message();
  EXPECT_EQ(*status, JobStatus::Canceled);
  const auto waited = job->wait(1s);
  ASSERT_TRUE(waited.has_value()) << waited.error().message();
  EXPECT_EQ(*waited, JobStatus::Canceled);
}

TEST_F(JobPlacementEndToEnd, AFailedBatchReportsFailedAndMemberResultsStay) {
  fixture_.failBatches(true);
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto job = parent->submitJob(qasm2Request(2));
  ASSERT_TRUE(job.has_value()) << job.error().message();

  const auto status = job->status();
  ASSERT_TRUE(status.has_value()) << status.error().message();
  EXPECT_EQ(*status, JobStatus::Failed);
  const auto counts = job->counts();
  ASSERT_TRUE(counts.has_value()) << counts.error().message();
  EXPECT_EQ(*counts, (Counts{{"0", 2}}));
}

TEST_F(JobPlacementEndToEnd, IdAndQueuePositionReachTheBatchJob) {
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto job = parent->submitJob(qasm2Request(1));
  ASSERT_TRUE(job.has_value()) << job.error().message();

  const auto id = job->id();
  ASSERT_TRUE(id.has_value()) << id.error().message();
  EXPECT_EQ(*id, "1");
  // Only a query on the parent's (batch) device Job sees this.
  fixture_.inject(MC_OP_QUERY_JOB_PROPERTY, kMulticoreAnyDetail,
                  kMulticoreTargetParent, 1, kQdmiErrorPermissionDenied);
  const auto position = job->queuePosition();
  ASSERT_FALSE(position.has_value());
  EXPECT_EQ(position.error().code(), ErrorCode::PermissionDenied)
      << position.error().message();
}

TEST_F(JobPlacementEndToEnd, PayloadAccessorsReachTheMemberJob) {
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto job = parent->submitJob(qasm2Request(7));
  ASSERT_TRUE(job.has_value()) << job.error().message();
  const auto status = job->wait(5s);
  ASSERT_TRUE(status.has_value()) << status.error().message();

  const auto format = job->payloadFormat();
  ASSERT_TRUE(format.has_value()) << format.error().message();
  EXPECT_EQ(*format, mqss::protocol::v1::CIRCUIT_FORMAT_QASM2);
  const auto payload = job->payload();
  ASSERT_TRUE(payload.has_value()) << payload.error().message();
  auto expectedPayload = qasm2();
  expectedPayload.push_back(std::byte{0});
  EXPECT_EQ(*payload, expectedPayload);
  const auto shots = job->shots();
  ASSERT_TRUE(shots.has_value()) << shots.error().message();
  EXPECT_EQ(shots->size(), 7U);

  const auto before = fixture_.events().size();
  const auto dense = job->denseStatevector();
  ASSERT_FALSE(dense.has_value());
  EXPECT_EQ(dense.error().code(), ErrorCode::NotSupported);
  EXPECT_EQ(fixture_.events().size(), before);
}

TEST_F(JobPlacementEndToEnd, SettersSubmitAndBatchMembershipAreRefused) {
  auto parent = open("mc");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto job = parent->submitJob(qasm2Request(1));
  ASSERT_TRUE(job.has_value()) << job.error().message();
  const auto before = fixture_.events().size();

  EXPECT_EQ(job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, qasm2())
                .error()
                .code(),
            ErrorCode::BadState);
  EXPECT_EQ(job->setNumShots(3).error().code(), ErrorCode::BadState);
  EXPECT_EQ(job->submit().error().code(), ErrorCode::BadState);
  const auto batch = parent->createBatchJob(std::span<const Job>(&*job, 1));
  ASSERT_FALSE(batch.has_value());
  EXPECT_EQ(batch.error().code(), ErrorCode::InvalidArgument);

  EXPECT_EQ(fixture_.events().size(), before);
}

} // namespace
