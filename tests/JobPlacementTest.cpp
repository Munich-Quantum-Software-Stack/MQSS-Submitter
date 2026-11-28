/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The submit guard, the batch capability, Job placement and the ChildBatch
// Job's release order, over the InstrumentedDriver fixture.

#include "fixtures/InstrumentedScenarioControl.h"

#include <cstddef>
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
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mqss::protocol::v1::CircuitFormat;
using mqss::submitter::Capability;
using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::JobRequest;
using mqss::submitter::Placement;
using mqss::submitter::Workflow;
using mqss::submitter::testing::fixtures::InstrumentedScenario;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::scenarioWithDevices;
using mqss::submitter::testing::fixtures::ScopedInstrumentedScenario;
using mqss::submitter::testing::fixtures::setChildren;

constexpr auto kQasm2 = CircuitFormat::CIRCUIT_FORMAT_QASM2;
constexpr std::string_view kDefaultDeviceName = "Instrumented Fake Device";

std::vector<std::byte> qasm2() {
  const std::string_view text = "OPENQASM 2.0;\nqreg q[1];\n";
  std::vector<std::byte> bytes;
  bytes.reserve(text.size());
  for (const char c : text) {
    bytes.push_back(static_cast<std::byte>(c));
  }
  return bytes;
}

JobRequest request(std::vector<std::byte> payload = qasm2()) {
  return JobRequest{
      .format = kQasm2, .payload = std::move(payload), .numShots = 4};
}

std::expected<Device, Error>
openDevice(std::string_view name = kDefaultDeviceName) {
  Client client;
  return client.openDevice(kInstrumentedDriverPath, std::string(name), {}, {});
}

// "Parent" with Child Device "Child", and a childless "Other".
InstrumentedScenario familyScenario() {
  auto scenario = scenarioWithDevices("1.3.3", {"Parent", "Child", "Other"});
  setChildren(scenario, 0, {1});
  return scenario;
}

// --- textual payload termination ---

constexpr CircuitFormat kTextualFormats[] = {
    CircuitFormat::CIRCUIT_FORMAT_QASM2,
    CircuitFormat::CIRCUIT_FORMAT_QASM3,
    CircuitFormat::CIRCUIT_FORMAT_QIRBASESTRING,
    CircuitFormat::CIRCUIT_FORMAT_QIRADAPTIVESTRING,
    CircuitFormat::CIRCUIT_FORMAT_IQMJSON,
};

TEST(JobPayload, TerminatesNonemptyTextualPayloads) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value());

  const std::vector<std::byte> input = {std::byte{'a'}, std::byte{'b'}};
  const std::vector<std::byte> expected = {std::byte{'a'}, std::byte{'b'},
                                           std::byte{0}};

  for (const auto format : kTextualFormats) {
    SCOPED_TRACE(static_cast<int>(format));
    auto job = device->createJob();
    ASSERT_TRUE(job.has_value());
    ASSERT_TRUE(job->setPayload(format, input).has_value());

    const auto payload = job->payload();
    ASSERT_TRUE(payload.has_value());
    EXPECT_EQ(*payload, expected);
  }
}

TEST(JobPayload, PreservesAlreadyTerminatedTextualPayloads) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value());

  const std::vector<std::byte> input = {std::byte{'a'}, std::byte{'b'},
                                        std::byte{0}};

  for (const auto format : kTextualFormats) {
    SCOPED_TRACE(static_cast<int>(format));
    auto job = device->createJob();
    ASSERT_TRUE(job.has_value());
    ASSERT_TRUE(job->setPayload(format, input).has_value());

    const auto payload = job->payload();
    ASSERT_TRUE(payload.has_value());
    EXPECT_EQ(*payload, input);
  }
}

TEST(JobPayload, PreservesEmptyTextualPayloads) {
  InstrumentedScenario scenario;
  scenario.acceptsEmptyProgram = true;
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value());

  for (const auto format : kTextualFormats) {
    SCOPED_TRACE(static_cast<int>(format));
    auto job = device->createJob();
    ASSERT_TRUE(job.has_value());
    ASSERT_TRUE(job->setPayload(format, {}).has_value());

    const auto payload = job->payload();
    ASSERT_TRUE(payload.has_value());
    EXPECT_TRUE(payload->empty());
  }
}

TEST(JobPayload, PreservesNonTextualPayloads) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value());

  constexpr CircuitFormat formats[] = {
      CircuitFormat::CIRCUIT_FORMAT_QIRBASEMODULE,
      CircuitFormat::CIRCUIT_FORMAT_QIRADAPTIVEMODULE,
      CircuitFormat::CIRCUIT_FORMAT_CALIBRATION,
      CircuitFormat::CIRCUIT_FORMAT_QPY,
  };

  const std::vector<std::byte> input = {std::byte{'a'}, std::byte{0},
                                        std::byte{'b'}};

  for (const auto format : formats) {
    SCOPED_TRACE(static_cast<int>(format));
    auto job = device->createJob();
    ASSERT_TRUE(job.has_value());
    ASSERT_TRUE(job->setPayload(format, input).has_value());

    const auto payload = job->payload();
    ASSERT_TRUE(payload.has_value());
    EXPECT_EQ(*payload, input);
  }
}

// --- the submit guard ---

TEST(JobSubmitGuard, SubmitWithoutAPayloadIsBadStateWithoutCallingQdmi) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());

  const auto submitted = job->submit();

  ASSERT_FALSE(submitted.has_value());
  EXPECT_EQ(submitted.error().code(), ErrorCode::BadState);
  EXPECT_NE(submitted.error().message().find("Payload is not set"),
            std::string::npos)
      << submitted.error().message();
  EXPECT_EQ(installed.counters().jobSubmitCount, 0);
}

TEST(JobSubmitGuard, ARefusedPayloadLeavesTheJobUnready) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_FALSE(job->setPayload(kQasm2, {}).has_value());

  const auto submitted = job->submit();

  ASSERT_FALSE(submitted.has_value());
  EXPECT_EQ(submitted.error().code(), ErrorCode::BadState);
  EXPECT_EQ(installed.counters().jobSubmitCount, 0);
}

TEST(JobSubmitGuard, AFailedReplacementUnreadiesUntilALaterUpdateSucceeds) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setPayload(kQasm2, qasm2()).has_value());
  // The format is accepted, the empty bytes are refused.
  ASSERT_FALSE(job->setPayload(kQasm2, {}).has_value());

  const auto blocked = job->submit();
  ASSERT_FALSE(blocked.has_value());
  EXPECT_EQ(blocked.error().code(), ErrorCode::BadState);
  EXPECT_EQ(installed.counters().jobSubmitCount, 0);

  ASSERT_TRUE(job->setPayload(kQasm2, qasm2()).has_value());
  const auto submitted = job->submit();
  EXPECT_TRUE(submitted.has_value()) << submitted.error().message();
  EXPECT_EQ(installed.counters().jobSubmitCount, 1);
}

TEST(JobSubmitGuard, ALocallyRefusedPayloadKeepsAReadyJobReady) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setPayload(kQasm2, qasm2()).has_value());
  const auto refused =
      job->setPayload(CircuitFormat::CIRCUIT_FORMAT_BATCHJOB, qasm2());
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code(), ErrorCode::InvalidArgument);

  const auto submitted = job->submit();

  EXPECT_TRUE(submitted.has_value()) << submitted.error().message();
}

TEST(JobSubmitGuard, AnEmptyPayloadTheDriverAcceptsIsReady) {
  InstrumentedScenario scenario;
  scenario.acceptsEmptyProgram = true;
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setPayload(kQasm2, {}).has_value());

  const auto submitted = job->submit();

  EXPECT_TRUE(submitted.has_value()) << submitted.error().message();
  EXPECT_EQ(installed.counters().jobSubmitCount, 1);
}

TEST(JobSubmitGuard, ReadinessMovesWithTheHandle) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setPayload(kQasm2, qasm2()).has_value());
  Job moved = std::move(*job);

  // NOLINTNEXTLINE(bugprone-use-after-move) -- the moved-from Job is the
  // subject.
  const auto fromMovedFrom = job->submit();
  ASSERT_FALSE(fromMovedFrom.has_value());
  EXPECT_EQ(fromMovedFrom.error().code(), ErrorCode::BadState);
  EXPECT_EQ(installed.counters().jobSubmitCount, 0);

  const auto submitted = moved.submit();
  EXPECT_TRUE(submitted.has_value()) << submitted.error().message();
}

// --- the batch capability ---

TEST(BatchCapability, TrueWhenTheDeviceAcceptsTheFormatAndAskedOnce) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  EXPECT_TRUE(device->supports(Capability::BatchJobs));
  const auto afterFirst = installed.counters();
  EXPECT_EQ(afterFirst.deviceCreateJobCount, 1);
  EXPECT_EQ(afterFirst.jobSetParameterCount, 1); // PROGRAMFORMAT only
  EXPECT_EQ(afterFirst.jobFreeCount, 1);
  EXPECT_EQ(afterFirst.jobSubmitCount, 0);

  EXPECT_TRUE(device->supports(Capability::BatchJobs));
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 1);
}

TEST(BatchCapability, FalseAndRememberedWhenTheDeviceRefusesTheFormat) {
  InstrumentedScenario scenario;
  scenario.refusesBatchJobFormat = true;
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  EXPECT_FALSE(device->supports(Capability::BatchJobs));
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 1);
  EXPECT_EQ(installed.counters().jobFreeCount, 1);

  EXPECT_FALSE(device->supports(Capability::BatchJobs));
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 1);
}

TEST(BatchCapability, AnotherHandleOfTheSameDeviceSharesTheAnswer) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto first = openDevice();
  ASSERT_TRUE(first.has_value()) << first.error().message();
  auto second = openDevice(); // same Driver control block while `first` lives
  ASSERT_TRUE(second.has_value()) << second.error().message();

  EXPECT_TRUE(first->supports(Capability::BatchJobs));
  EXPECT_TRUE(second->supports(Capability::BatchJobs));
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 1);
}

TEST(BatchCapability, AParentAndItsChildAreEachAsked) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto child = openDevice("Child");
  ASSERT_TRUE(child.has_value()) << child.error().message();

  EXPECT_TRUE(parent->supports(Capability::BatchJobs));
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 1);
  EXPECT_TRUE(child->supports(Capability::BatchJobs));
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 2);
}

TEST(BatchCapability, FalseWithoutADriverCallBefore1_3_1) {
  const ScopedInstrumentedScenario installed{
      scenarioWithDevices("1.3.0", {kDefaultDeviceName})};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  EXPECT_FALSE(device->supports(Capability::BatchJobs));
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 0);
}

// --- placement ---

TEST(JobPlacement, AutoOnAParentRunsChildBatchRoutedToBothJobs) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto job = parent->submitJob(request());

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildBatch);
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 2);
  EXPECT_EQ(installed.counters().jobSubmitCount, 1);
  // The InstrumentedDriver's batch Job has no status of its own; its member
  // Job holds the results.
  const auto status = job->status();
  ASSERT_FALSE(status.has_value());
  EXPECT_EQ(status.error().code(), ErrorCode::NotSupported);
  const auto shots = job->shots();
  ASSERT_TRUE(shots.has_value()) << shots.error().message();
  EXPECT_EQ(shots->size(), 4U);
  const auto numShots = job->numShots();
  ASSERT_TRUE(numShots.has_value()) << numShots.error().message();
  EXPECT_EQ(*numShots, 4U);
}

TEST(JobPlacement, OnAChildRunsChildBatchOnIt) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto child = openDevice("Child");
  ASSERT_TRUE(child.has_value()) << child.error().message();

  auto job = parent->submitJob(request(), Placement::On(*child));

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildBatch);
}

TEST(JobPlacement, AutoRemembersARefusedBatchFormat) {
  auto scenario = familyScenario();
  scenario.refusesBatchJobFormat = true;
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto job = parent->submitJob(request());

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildStandalone);
  EXPECT_EQ(installed.counters().jobFreeCount, 1); // the refused batch Job
  const int created = installed.counters().deviceCreateJobCount;
  EXPECT_FALSE(parent->supports(Capability::BatchJobs));
  EXPECT_EQ(installed.counters().deviceCreateJobCount, created);
}

TEST(JobPlacement, OnADeviceThatIsNotAChildIsInvalidArgumentWithoutQdmi) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto other = openDevice("Other");
  ASSERT_TRUE(other.has_value()) << other.error().message();

  const auto job = parent->submitJob(request(), Placement::On(*other));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(job.error().message().find("Other is not a Child Device of Parent"),
            std::string::npos)
      << job.error().message();
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 0);
}

TEST(JobPlacement, OnWithAnUnusableChildListNamesTheListsError) {
  auto scenario = familyScenario();
  scenario.children.at(0).firstCallStatus = -8; // QDMI_ERROR_PERMISSIONDENIED
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto child = openDevice("Child");
  ASSERT_TRUE(child.has_value()) << child.error().message();
  const auto children = parent->children();
  ASSERT_FALSE(children.has_value());

  const auto job = parent->submitJob(request(), Placement::On(*child));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(job.error().message().find(children.error().message()),
            std::string::npos)
      << job.error().message();
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 0);
}

TEST(JobPlacement, AutoWithAnUnusableChildListRunsStandaloneAndSaysWhy) {
  auto scenario = familyScenario();
  scenario.children.at(0).firstCallStatus = -8;
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  const auto children = parent->children();
  ASSERT_FALSE(children.has_value());

  auto ran = parent->submitJob(request());
  ASSERT_TRUE(ran.has_value()) << ran.error().message();
  EXPECT_EQ(ran->workflow(), Workflow::Standalone);

  const auto failed = parent->submitJob(request({}));
  ASSERT_FALSE(failed.has_value());
  EXPECT_EQ(failed.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(failed.error().message(),
            "every placement failed: Standalone on Parent: set payload: "
            "payload; child workflows skipped: " +
                children.error().message());
}

TEST(JobPlacement, AutoBefore1_3_1RunsStandalone) {
  const ScopedInstrumentedScenario installed{
      scenarioWithDevices("1.3.0", {kDefaultDeviceName})};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  auto job = device->submitJob(request());

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::Standalone);
}

TEST(JobPlacement, AutoOnAChildlessDeviceReturnsTheErrorUnchanged) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto job = device->submitJob(request({}));

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(job.error().message(), "payload");
}

TEST(JobPlacement, SelfMakesOneAttemptAndReturnsTheErrorUnchanged) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  const auto job = parent->submitJob(request({}), Placement::Self());

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(job.error().message(), "payload");
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 1);
}

TEST(JobPlacement, SubmitJobRefusesTheBatchFormatWithoutQdmi) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  const auto job = parent->submitJob(
      JobRequest{.format = CircuitFormat::CIRCUIT_FORMAT_BATCHJOB,
                 .payload = qasm2(),
                 .numShots = 1});

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(job.error().message(), "payload format BATCHJOB is set by "
                                   "Device::createBatchJob, not by submitJob");
  EXPECT_EQ(installed.counters().deviceCreateJobCount, 0);
}

TEST(JobPlacement, OnlySubmitJobSetsAWorkflow) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  auto device = openDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  auto staged = device->createJob();
  ASSERT_TRUE(staged.has_value());
  EXPECT_FALSE(staged->workflow().has_value());
  auto configured = device->createJob(request());
  ASSERT_TRUE(configured.has_value());
  EXPECT_FALSE(configured->workflow().has_value());
  auto batch = device->createBatchJob(std::span<const Job>(&*configured, 1));
  ASSERT_TRUE(batch.has_value()) << batch.error().message();
  EXPECT_FALSE(batch->workflow().has_value());

  auto submitted = device->submitJob(request());
  ASSERT_TRUE(submitted.has_value()) << submitted.error().message();
  EXPECT_EQ(submitted->workflow(), Workflow::Standalone);
  const auto id = submitted->id();
  ASSERT_TRUE(id.has_value()) << id.error().message();
  auto retrieved = device->retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value()) << retrieved.error().message();
  EXPECT_FALSE(retrieved->workflow().has_value());
}

TEST(JobPlacement, AChildBatchJobRefusesSettersSubmitAndBatchMembership) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto job = parent->submitJob(request());
  ASSERT_TRUE(job.has_value()) << job.error().message();
  ASSERT_EQ(job->workflow(), Workflow::ChildBatch);
  const auto before = installed.counters();

  const auto payloadSet = job->setPayload(kQasm2, qasm2());
  ASSERT_FALSE(payloadSet.has_value());
  EXPECT_EQ(payloadSet.error().code(), ErrorCode::BadState);
  const auto shotsSet = job->setNumShots(2);
  ASSERT_FALSE(shotsSet.has_value());
  EXPECT_EQ(shotsSet.error().code(), ErrorCode::BadState);
  const auto submitted = job->submit();
  ASSERT_FALSE(submitted.has_value());
  EXPECT_EQ(submitted.error().code(), ErrorCode::BadState);
  const auto batch = parent->createBatchJob(std::span<const Job>(&*job, 1));
  ASSERT_FALSE(batch.has_value());
  EXPECT_EQ(batch.error().code(), ErrorCode::InvalidArgument);

  const auto after = installed.counters();
  EXPECT_EQ(after.jobSetParameterCount, before.jobSetParameterCount);
  EXPECT_EQ(after.jobSubmitCount, before.jobSubmitCount);
  EXPECT_EQ(after.deviceCreateJobCount, before.deviceCreateJobCount);
}

// --- the ChildBatch Job's release order ---

TEST(ChildBatchRelease, TheCounterSeesAMemberFreedBeforeItsBatch) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto child = openDevice("Child");
  ASSERT_TRUE(child.has_value()) << child.error().message();
  std::optional<Job> member;
  {
    auto created = child->createJob(request());
    ASSERT_TRUE(created.has_value());
    member.emplace(std::move(*created));
  }
  auto batch = parent->createBatchJob(std::span<const Job>(&*member, 1));
  ASSERT_TRUE(batch.has_value()) << batch.error().message();

  member.reset();

  EXPECT_EQ(installed.counters().memberFreedBeforeBatchCount, 1);
}

TEST(ChildBatchRelease, DestroyingAChildBatchJobFreesTheBatchFirst) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  {
    auto job = parent->submitJob(request());
    ASSERT_TRUE(job.has_value()) << job.error().message();
    ASSERT_EQ(job->workflow(), Workflow::ChildBatch);
  }
  EXPECT_EQ(installed.counters().jobFreeCount, 2);
  EXPECT_EQ(installed.counters().memberFreedBeforeBatchCount, 0);
}

TEST(ChildBatchRelease, MoveAssignmentFreesAnOverwrittenBatchFirst) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  auto child = openDevice("Child");
  ASSERT_TRUE(child.has_value()) << child.error().message();
  {
    auto first = parent->submitJob(request());
    auto second = parent->submitJob(request());
    auto third = parent->submitJob(request());
    auto plain = child->createJob(request());
    auto another = child->createJob(request());
    ASSERT_TRUE(first.has_value() && second.has_value() && third.has_value() &&
                plain.has_value() && another.has_value());

    *plain = std::move(*first); // a ChildBatch Job onto a plain Job
    EXPECT_EQ(installed.counters().jobFreeCount, 1);
    *plain = std::move(*second); // a ChildBatch Job onto a ChildBatch Job
    EXPECT_EQ(installed.counters().jobFreeCount, 3);
    *plain = std::move(*another); // a plain Job onto a ChildBatch Job
    EXPECT_EQ(installed.counters().jobFreeCount, 5);
    // NOLINTNEXTLINE(bugprone-use-after-move) -- the moved-from Job is the
    // target.
    *first = std::move(*third); // a ChildBatch Job onto a moved-from Job
    EXPECT_EQ(installed.counters().jobFreeCount, 5);
    EXPECT_EQ(installed.counters().memberFreedBeforeBatchCount, 0);
  }
  EXPECT_EQ(installed.counters().jobFreeCount, 8);
  EXPECT_EQ(installed.counters().memberFreedBeforeBatchCount, 0);
}

TEST(ChildBatchRelease, AMovedFromHandleFreesNothing) {
  const ScopedInstrumentedScenario installed{familyScenario()};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();
  std::optional<Job> holder;
  {
    auto job = parent->submitJob(request());
    ASSERT_TRUE(job.has_value()) << job.error().message();
    holder.emplace(std::move(*job));
  } // the moved-from handle is destroyed here
  EXPECT_EQ(installed.counters().jobFreeCount, 0);

  holder.reset();

  EXPECT_EQ(installed.counters().jobFreeCount, 2);
  EXPECT_EQ(installed.counters().memberFreedBeforeBatchCount, 0);
}

TEST(ChildBatchRelease, ARefusedBatchSubmitFreesTheBatchFirstAndFallsBack) {
  auto scenario = familyScenario();
  scenario.batchSubmitStatus = -9; // QDMI_ERROR_NOTSUPPORTED: definitive
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  auto parent = openDevice("Parent");
  ASSERT_TRUE(parent.has_value()) << parent.error().message();

  auto job = parent->submitJob(request());

  ASSERT_TRUE(job.has_value()) << job.error().message();
  EXPECT_EQ(job->workflow(), Workflow::ChildStandalone);
  EXPECT_EQ(installed.counters().jobFreeCount, 2);
  EXPECT_EQ(installed.counters().memberFreedBeforeBatchCount, 0);
}

} // namespace
