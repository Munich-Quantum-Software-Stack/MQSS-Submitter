/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Re-attachment and batch Job tests.
//
// Exercised against the InstrumentedDriver double rather than the real,
// vendored QDMI v1.3.3 example Driver/Device, which is not a conforming
// fixture for either feature: its `device_session_retrieve_device_job_by_id`
// is an unconditional `QDMI_ERROR_NOTSUPPORTED` stub, and its
// `device_job_set_parameter` rejects `QDMI_PROGRAM_FORMAT_BATCHJOB` outright
// (its program format allow-list only covers
// QASM2/QIRBASESTRING/QIRBASEMODULE/CALIBRATION). The tests follow the
// contract the QDMI headers document, not the example Device's gaps.

#include "fixtures/InstrumentedScenarioControl.h"
#include "fixtures/ScopedQdmiConf.h"
#include "fixtures/ScopedTempPath.h"

#include <algorithm>
#include <expected>
#include <filesystem>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Capability.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <span>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

using mqss::submitter::Capability;
using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::JobRequest;
using mqss::submitter::JobStatus;
using mqss::submitter::testing::fixtures::currentQdmiConf;
using mqss::submitter::testing::fixtures::InstrumentedScenario;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::kQdmiConfStartingValues;
using mqss::submitter::testing::fixtures::mappedInstrumentedCounters;
using mqss::submitter::testing::fixtures::scenarioWithDevices;
using mqss::submitter::testing::fixtures::ScopedInstrumentedScenario;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;
using mqss::submitter::testing::fixtures::ScopedTempPath;

std::expected<Device, Error> openInstrumentedDevice() {
  Client client;
  return client.openDevice(kInstrumentedDriverPath, "Instrumented Fake Device",
                           {}, {});
}

std::expected<Device, Error> openNonQdmi133Device() {
  // The example Driver reads $QDMI_CONF only while it loads, so the
  // override lasts for this open alone.
  const ScopedQdmiConf scopedConf{kExampleDriverV1_3_2ConfigPath};
  Client client;
  return client.openDevice(kExampleDriverV1_3_2Path, "C++ Device with 5 qubits",
                           {}, {});
}

std::vector<std::byte> toBytes(std::string_view text) {
  std::vector<std::byte> bytes(text.size());
  std::ranges::transform(text, bytes.begin(),
                         [](char c) { return static_cast<std::byte>(c); });
  return bytes;
}

const std::vector<std::byte> &sampleQasm2() {
  static const std::vector<std::byte> bytes =
      toBytes("OPENQASM 2.0;\ninclude \"qelib1.inc\";\nqreg q[5];\ncreg c[5];\n"
              "cx q[0],q[1];\nmeasure q -> c;\n");
  return bytes;
}

// --- Re-attachment ---

TEST(ReattachmentAndBatchJobs,
     RetrievedJobReportsSameIdStatusAndEchoedFieldsAsTheOriginal) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->setNumShots(5).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto id = job->id();
  ASSERT_TRUE(id.has_value());
  const auto status = job->status();
  const auto format = job->payloadFormat();
  const auto shotCount = job->numShots();
  ASSERT_TRUE(status.has_value());
  ASSERT_TRUE(format.has_value());
  ASSERT_TRUE(shotCount.has_value());

  const auto retrieved = device->retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value());

  const auto retrievedId = retrieved->id();
  ASSERT_TRUE(retrievedId.has_value());
  EXPECT_EQ(*retrievedId, *id);
  const auto retrievedStatus = retrieved->status();
  ASSERT_TRUE(retrievedStatus.has_value());
  EXPECT_EQ(*retrievedStatus, *status);
  const auto retrievedFormat = retrieved->payloadFormat();
  ASSERT_TRUE(retrievedFormat.has_value());
  EXPECT_EQ(*retrievedFormat, *format);
  const auto retrievedShotCount = retrieved->numShots();
  ASSERT_TRUE(retrievedShotCount.has_value());
  EXPECT_EQ(*retrievedShotCount, *shotCount);
}

TEST(ReattachmentAndBatchJobs,
     SetPayloadOnARetrievedJobIsBadStateWithoutCallingQdmi) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto id = job->id();
  ASSERT_TRUE(id.has_value());
  auto retrieved = device->retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value());

  const auto before = mappedInstrumentedCounters();
  ASSERT_TRUE(before.has_value());
  const auto result = retrieved->setPayload(
      mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
  const auto after = mappedInstrumentedCounters();
  ASSERT_TRUE(after.has_value());
  EXPECT_EQ(after->jobSetParameterCount, before->jobSetParameterCount)
      << "setPayload on a retrieved job must never reach QDMI_job_"
         "set_parameter";
}

TEST(ReattachmentAndBatchJobs,
     SetNumShotsOnARetrievedJobIsBadStateWithoutCallingQdmi) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto id = job->id();
  ASSERT_TRUE(id.has_value());
  auto retrieved = device->retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value());

  const auto before = mappedInstrumentedCounters();
  ASSERT_TRUE(before.has_value());
  const auto result = retrieved->setNumShots(5);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
  const auto after = mappedInstrumentedCounters();
  ASSERT_TRUE(after.has_value());
  EXPECT_EQ(after->jobSetParameterCount, before->jobSetParameterCount)
      << "setNumShots on a retrieved job must never reach QDMI_job_"
         "set_parameter";
}

TEST(ReattachmentAndBatchJobs,
     SubmitOnARetrievedJobIsBadStateWithoutCallingQdmi) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto id = job->id();
  ASSERT_TRUE(id.has_value());
  auto retrieved = device->retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value());

  const auto before = mappedInstrumentedCounters();
  ASSERT_TRUE(before.has_value());
  const auto result = retrieved->submit();

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
  const auto after = mappedInstrumentedCounters();
  ASSERT_TRUE(after.has_value());
  EXPECT_EQ(after->jobSubmitCount, before->jobSubmitCount)
      << "submit on a retrieved job must never reach QDMI_job_submit";
}

TEST(ReattachmentAndBatchJobs,
     RetrieveJobOnNonQdmi133VersionsRefusesWithNotSupported) {
  auto device = openNonQdmi133Device();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto result = device->retrieveJob("any-id");

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotSupported);
}

// --- Batch jobs ---

TEST(ReattachmentAndBatchJobs,
     BatchJobSubmitsEachConstituentJobIndependentlyQueryable) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job1 = device->createJob();
  auto job2 = device->createJob();
  ASSERT_TRUE(job1.has_value());
  ASSERT_TRUE(job2.has_value());
  ASSERT_TRUE(
      job1->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(
      job2->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());

  std::vector<Job> members;
  members.push_back(std::move(*job1));
  members.push_back(std::move(*job2));

  auto batch = device->createBatchJob(members);
  ASSERT_TRUE(batch.has_value());

  ASSERT_TRUE(batch->submit().has_value());

  for (const Job &member : members) {
    const auto status = member.status();
    ASSERT_TRUE(status.has_value());
    EXPECT_EQ(*status, JobStatus::Done);
  }

  const auto batchStatus = batch->status();
  ASSERT_FALSE(batchStatus.has_value());
  EXPECT_EQ(batchStatus.error().code(), ErrorCode::NotSupported);

  const auto batchCancel = batch->cancel();
  ASSERT_FALSE(batchCancel.has_value());
  EXPECT_EQ(batchCancel.error().code(), ErrorCode::NotSupported);
}

TEST(ReattachmentAndBatchJobs,
     SubmittingABatchContainingAnAlreadySubmittedJobIsBadState) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job1 = device->createJob();
  auto job2 = device->createJob();
  ASSERT_TRUE(job1.has_value());
  ASSERT_TRUE(job2.has_value());
  ASSERT_TRUE(
      job1->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job1->submit().has_value());

  std::vector<Job> members;
  members.push_back(std::move(*job1));
  members.push_back(std::move(*job2));

  auto batch = device->createBatchJob(members);
  ASSERT_TRUE(batch.has_value());

  const auto result = batch->submit();

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
}

// --- Empty Payloads ---

TEST(ReattachmentAndBatchJobs, EmptyPayloadReachesTheDriverAsAnEmptyProgram) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());

  const auto result =
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, {});

  ASSERT_FALSE(result.has_value())
      << "an empty Payload must not become a support probe that succeeds";
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
}

TEST(ReattachmentAndBatchJobs, EmptyBatchReachesTheDriverAsAnEmptyProgram) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto batch = device->createBatchJob({});

  ASSERT_FALSE(batch.has_value());
  EXPECT_EQ(batch.error().code(), ErrorCode::InvalidArgument);
}

// --- createBatchJob checks ---

TEST(ReattachmentAndBatchJobs,
     CreateBatchJobRejectsAMovedFromJobWithoutADriverCall) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value());
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  const Job keeper = std::move(*job);
  const auto before = installed.counters();

  // NOLINTNEXTLINE(bugprone-use-after-move) -- the moved-from Job is the input.
  const auto batch = device->createBatchJob(std::span<const Job>(&*job, 1));

  ASSERT_FALSE(batch.has_value());
  EXPECT_EQ(batch.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(installed.counters().deviceCreateJobCount,
            before.deviceCreateJobCount);
  EXPECT_EQ(installed.counters().jobSetParameterCount,
            before.jobSetParameterCount);
}

TEST(ReattachmentAndBatchJobs, CreateBatchJobRejectsAJobFromADifferentDriver) {
  // A copy of the fixture at another path is a different Driver: its own
  // dlopen instance and its own DriverImpl. Declared first, so it is removed
  // last, after every handle into the copy is gone.
  const ScopedTempPath copy{
      std::filesystem::temp_directory_path() /
      ("mqss-instrumented-driver-copy-" + std::to_string(getpid()) + ".so")};
  std::filesystem::copy_file(kInstrumentedDriverPath, copy.path(),
                             std::filesystem::copy_options::overwrite_existing);
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  auto otherDevice =
      client.openDevice(copy.path(), "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value());
  ASSERT_TRUE(otherDevice.has_value());
  auto foreignJob = otherDevice->createJob();
  ASSERT_TRUE(foreignJob.has_value());
  const auto before = installed.counters();

  const auto batch =
      device->createBatchJob(std::span<const Job>(&*foreignJob, 1));

  ASSERT_FALSE(batch.has_value());
  EXPECT_EQ(batch.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(installed.counters().deviceCreateJobCount,
            before.deviceCreateJobCount);
  EXPECT_EQ(installed.counters().jobSetParameterCount,
            before.jobSetParameterCount);
}

// --- Spec Version gate ---

TEST(ReattachmentAndBatchJobs,
     CreateBatchJobBeforeSpecVersion1_3_1IsInvalidArgumentWithoutADriverCall) {
  for (const char *version : {"1.2.0", "1.3.0"}) {
    SCOPED_TRACE(version);
    const ScopedInstrumentedScenario installed{
        scenarioWithDevices(version, {"Instrumented Fake Device"})};
    ASSERT_TRUE(installed.loaded());
    Client client;
    auto device = client.openDevice(kInstrumentedDriverPath,
                                    "Instrumented Fake Device", {}, {});
    ASSERT_TRUE(device.has_value()) << device.error().message();
    ASSERT_FALSE(device->supports(Capability::BatchJobs));
    auto member = device->createJob();
    ASSERT_TRUE(member.has_value());
    const auto before = installed.counters();

    const auto batch =
        device->createBatchJob(std::span<const Job>(&*member, 1));

    ASSERT_FALSE(batch.has_value());
    EXPECT_EQ(batch.error().code(), ErrorCode::InvalidArgument);
    EXPECT_NE(batch.error().message().find("1.3.1"), std::string::npos)
        << batch.error().message();
    EXPECT_EQ(installed.counters().deviceCreateJobCount,
              before.deviceCreateJobCount);
    EXPECT_EQ(installed.counters().jobSetParameterCount,
              before.jobSetParameterCount);
  }
}

TEST(ReattachmentAndBatchJobs,
     CreateBatchJobChecksTheSpecVersionBeforeAMovedFromJob) {
  const ScopedInstrumentedScenario installed{
      scenarioWithDevices("1.3.0", {"Instrumented Fake Device"})};
  ASSERT_TRUE(installed.loaded());
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  const Job keeper = std::move(*job);

  // NOLINTNEXTLINE(bugprone-use-after-move) -- the moved-from Job is the input.
  const auto batch = device->createBatchJob(std::span<const Job>(&*job, 1));

  ASSERT_FALSE(batch.has_value());
  EXPECT_EQ(batch.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(batch.error().message().find("1.3.1"), std::string::npos)
      << batch.error().message();
}

TEST(ReattachmentAndBatchJobs,
     CreateBatchJobThatTheDriverRefusesPassesTheDriversErrorThrough) {
  InstrumentedScenario scenario;
  scenario.refusesBatchJobFormat = true;
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  ASSERT_FALSE(device->supports(Capability::BatchJobs));
  auto member = device->createJob();
  ASSERT_TRUE(member.has_value());

  const auto batch = device->createBatchJob(std::span<const Job>(&*member, 1));

  ASSERT_FALSE(batch.has_value());
  EXPECT_EQ(batch.error().code(), ErrorCode::NotSupported);
}

TEST(ReattachmentAndBatchJobs,
     CreateBatchJobFromSpecVersion1_3_1SetsTheBatchFormatAndSubmitsEachJob) {
  // 1.3.1 is the first Spec Version with a batch format, so the gate must
  // let it through, not only 1.3.3.
  for (const char *version : {"1.3.1", "1.3.2", "1.3.3"}) {
    SCOPED_TRACE(version);
    const ScopedInstrumentedScenario installed{
        scenarioWithDevices(version, {"Instrumented Fake Device"})};
    ASSERT_TRUE(installed.loaded());
    Client client;
    auto device = client.openDevice(kInstrumentedDriverPath,
                                    "Instrumented Fake Device", {}, {});
    ASSERT_TRUE(device.has_value()) << device.error().message();
    ASSERT_TRUE(device->supports(Capability::BatchJobs));
    std::vector<Job> members;
    for (int index = 0; index < 2; ++index) {
      auto member = device->createJob();
      ASSERT_TRUE(member.has_value()) << member.error().message();
      ASSERT_TRUE(member
                      ->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                                   sampleQasm2())
                      .has_value());
      members.push_back(std::move(*member));
    }

    auto batch = device->createBatchJob(members);

    ASSERT_TRUE(batch.has_value()) << batch.error().message();
    const auto format = batch->payloadFormat();
    ASSERT_TRUE(format.has_value()) << format.error().message();
    EXPECT_EQ(*format, mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB);
    ASSERT_TRUE(batch->submit().has_value());
    for (const Job &member : members) {
      const auto status = member.status();
      ASSERT_TRUE(status.has_value()) << status.error().message();
      EXPECT_EQ(*status, JobStatus::Done);
    }
  }
}

// --- The batch Payload format ---

TEST(ReattachmentAndBatchJobs,
     SetPayloadWithTheBatchFormatIsInvalidArgumentWithoutADriverCall) {
  // Refused whatever the Spec Version: before the batch format exists, at
  // the first version that has it, and at the newest.
  for (const char *version : {"1.2.0", "1.3.1", "1.3.3"}) {
    SCOPED_TRACE(version);
    const ScopedInstrumentedScenario installed{
        scenarioWithDevices(version, {"Instrumented Fake Device"})};
    ASSERT_TRUE(installed.loaded());
    Client client;
    auto device = client.openDevice(kInstrumentedDriverPath,
                                    "Instrumented Fake Device", {}, {});
    ASSERT_TRUE(device.has_value()) << device.error().message();
    auto job = device->createJob();
    ASSERT_TRUE(job.has_value());
    const auto before = installed.counters();

    const auto result = job->setPayload(
        mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB, sampleQasm2());

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
    EXPECT_NE(result.error().message().find("createBatchJob"),
              std::string::npos)
        << result.error().message();
    EXPECT_EQ(installed.counters().jobSetParameterCount,
              before.jobSetParameterCount);
  }
}

TEST(ReattachmentAndBatchJobs,
     SetPayloadWithTheBatchFormatOnARetrievedJobIsStillBadState) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto id = job->id();
  ASSERT_TRUE(id.has_value());
  auto retrieved = device->retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value());

  const auto result = retrieved->setPayload(
      mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB, sampleQasm2());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
}

TEST(ReattachmentAndBatchJobs, CreateJobWithTheBatchFormatIsInvalidArgument) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  const auto before = installed.counters();

  const auto job = device->createJob(
      JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB,
                 .payload = sampleQasm2(),
                 .numShots = 1});

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
  // createJob(request) allocates its Job before it sets the Payload.
  EXPECT_EQ(installed.counters().deviceCreateJobCount,
            before.deviceCreateJobCount + 1);
  EXPECT_EQ(installed.counters().jobSetParameterCount,
            before.jobSetParameterCount);
}

// --- The real-Device helper leaves QDMI_CONF as it found it ---

TEST(ReattachmentAndBatchJobs,
     NonQdmi133DeviceHelperRestoresQdmiConfAndLoadsItsOwnConfig) {
  for (const char *startingValue : kQdmiConfStartingValues) {
    SCOPED_TRACE(startingValue == nullptr ? "QDMI_CONF unset" : startingValue);
    const ScopedQdmiConf start{startingValue};
    const auto before = currentQdmiConf();

    // Released at the end of the iteration, before the next open.
    const auto device = openNonQdmi133Device();

    EXPECT_EQ(currentQdmiConf(), before);
    ASSERT_TRUE(device.has_value()) << device.error().message();
    const auto version = device->libraryVersion();
    ASSERT_TRUE(version.has_value()) << version.error().message();
    EXPECT_EQ(*version, "1.3.2");
  }
}

} // namespace
