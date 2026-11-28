/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Exercised against the real, vendored QDMI v1.3.3 example Driver/Device for
// the full happy path, echoed fields, and cancel: its job_check randomly flips
// a Running Job to Done on each call, which is a real (if noisy) stand-in for
// a Job that takes an unpredictable number of polls to finish. The
// hand-written InstrumentedDriver double
// (tests/fixtures/InstrumentedDriver.cpp) covers what the real example Device
// cannot exercise deterministically: a Job that never completes (the timeout
// and blocking-wait tests) and queue position.

#include "fixtures/ScopedQdmiConf.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <limits>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace std::chrono_literals;
using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::JobRequest;
using mqss::submitter::JobStatus;
using mqss::submitter::SessionConfig;
using mqss::submitter::testing::fixtures::currentQdmiConf;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::kQdmiConfStartingValues;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

constexpr const char *kRealDeviceName = "C++ Device with 5 qubits";
constexpr const char *kInstrumentedDeviceName = "Instrumented Fake Device";

// The InstrumentedDriver double treats these shot counts as behavior
// switches rather than real shot counts, handing back a Job whose status
// never advances past Running, or one that reports Queued -- something the
// real example Device's random completion cannot guarantee within
// a bounded test.
constexpr std::uint64_t kNeverCompletingShotCount = 999999;
constexpr std::uint64_t kQueuedShotCount = 888888;
// A Job that ends Failed, and one whose status QDMI does not define.
constexpr std::uint64_t kFailedShotCount = 555555;
constexpr std::uint64_t kUndefinedStatusShotCount = 444444;

// Forces QDMI_job_set_parameter(JobParameterShotsNum) to reject the call --
// a real Driver can refuse a shot count it does not like even though the
// call shape is otherwise valid.
constexpr std::uint64_t kRejectedNumShotsSentinel =
    std::numeric_limits<std::uint64_t>::max();

std::vector<std::byte> toBytes(std::string_view text) {
  std::vector<std::byte> bytes(text.size());
  std::ranges::transform(text, bytes.begin(),
                         [](char c) { return static_cast<std::byte>(c); });
  return bytes;
}

std::expected<Device, Error> openRealDevice() {
  // The example Driver reads $QDMI_CONF only while it loads, so the
  // override lasts for this open alone.
  const ScopedQdmiConf scopedConf;
  Client client;
  // The real example Driver only allows the job interface in READWRITE mode,
  // which it grants only for a non-empty TOKEN -- an empty (default) TOKEN
  // opens it READONLY, and every job operation below would otherwise fail
  // with PermissionDenied.
  return client.openDevice(kExampleDriverV133Path, kRealDeviceName,
                           SessionConfig{.token = "job-lifecycle-test"}, {});
}

std::expected<Device, Error> openInstrumentedDevice() {
  Client client;
  return client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName, {},
                           {});
}

std::expected<Device, Error> openNonQdmi133Device() {
  // The example Driver reads $QDMI_CONF only while it loads, so the
  // override lasts for this open alone.
  const ScopedQdmiConf scopedConf{kExampleDriverV1_3_2ConfigPath};
  Client client;
  return client.openDevice(
      kExampleDriverV1_3_2Path, kRealDeviceName,
      SessionConfig{.token = "job-lifecycle-test-non-1-3-3"}, {});
}

const std::vector<std::byte> &sampleQasm2() {
  static const std::vector<std::byte> bytes =
      toBytes("OPENQASM 2.0;\ninclude \"qelib1.inc\";\nqreg q[5];\ncreg c[5];\n"
              "cx q[0],q[1];\nmeasure q -> c;\n");
  return bytes;
}

// --- create ---

TEST(JobLifecycle, CreateJobStartsInCreatedStatus) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());

  const auto status = job->status();
  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(*status, JobStatus::Created);
}

// --- full happy path ---

TEST(JobLifecycle, FullHappyPathReachesDoneThroughSubmitAndWait) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());

  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->setNumShots(5).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto finalStatus = job->wait(2s);

  ASSERT_TRUE(finalStatus.has_value())
      << "wait() timed out before the real example Device's job_wait ever "
         "reported Done";
  EXPECT_EQ(*finalStatus, JobStatus::Done);
}

// --- echoed fields ---

TEST(JobLifecycle, EchoedFieldsMatchWhatWasSetBeforeSubmit) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->setNumShots(5).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto id = job->id();
  const auto format = job->payloadFormat();
  const auto shotCount = job->numShots();

  ASSERT_TRUE(id.has_value());
  EXPECT_FALSE(id->empty());
  ASSERT_TRUE(format.has_value());
  EXPECT_EQ(*format, mqss::protocol::v1::CIRCUIT_FORMAT_QASM2);
  ASSERT_TRUE(shotCount.has_value());
  EXPECT_EQ(*shotCount, 5U);
}

// The real example Device's job_query_property never implements
// QDMI_DEVICE_JOB_PROPERTY_PROGRAM (only ID, PROGRAMFORMAT and SHOTSNUM),
// so echoing the payload bytes back is exercised against the
// InstrumentedDriver double instead, which does implement it.
TEST(JobLifecycle, EchoedPayloadMatchesWhatWasSetOnTheInstrumentedDriver) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());

  const auto payload = job->payload();

  ASSERT_TRUE(payload.has_value());
  auto expectedPayload = sampleQasm2();
  expectedPayload.push_back(std::byte{0});
  EXPECT_EQ(*payload, expectedPayload);
}

TEST(JobLifecycle, EchoedProgramIsNotSupportedOnTheRealExampleDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());

  const auto payload = job->payload();

  ASSERT_FALSE(payload.has_value());
  EXPECT_EQ(payload.error().code(), ErrorCode::NotSupported);
}

// --- cancel ---

TEST(JobLifecycle, CancelImmediatelyAfterSubmitTransitionsToCanceled) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->setNumShots(1).has_value());
  ASSERT_TRUE(job->submit().has_value());

  ASSERT_TRUE(job->cancel().has_value());

  const auto status = job->status();
  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(*status, JobStatus::Canceled);
}

// --- wait() respects its timeout ---

TEST(JobLifecycle,
     WaitOnAJobThatNeverCompletesReturnsTimeoutRatherThanHanging) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(kNeverCompletingShotCount).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto result = job->wait(1s);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::Timeout);
}

// --- `wait()` calls QDMI's native blocking `QDMI_job_wait`, so a call in
// flight holds up other calls on the same Driver, including calls on a
// different Job. This test pins that documented tradeoff.

TEST(JobLifecycle,
     WaitingOnOneJobNowBlocksAStatusCheckOnAnotherJobOnTheSameDriver) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto slowJob = device->createJob();
  ASSERT_TRUE(slowJob.has_value());
  ASSERT_TRUE(slowJob->setNumShots(kNeverCompletingShotCount).has_value());
  ASSERT_TRUE(
      slowJob
          ->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(slowJob->submit().has_value());

  auto otherJob = device->createJob();
  ASSERT_TRUE(otherJob.has_value());

  // Captured rather than asserted-on directly inside the background thread:
  // gtest assertions are not safe to race against the main thread's own.
  std::expected<JobStatus, Error> waitResult{JobStatus::Created};
  std::thread waiter([&] { waitResult = slowJob->wait(1s); });

  // Give the background wait a chance to actually be in flight and holding
  // the instrumented Driver's job mutex.
  std::this_thread::sleep_for(50ms);

  const auto before = std::chrono::steady_clock::now();
  const auto status = otherJob->status();
  const auto elapsed = std::chrono::steady_clock::now() - before;

  waiter.join();

  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(*status, JobStatus::Created);
  EXPECT_GT(elapsed, 100ms)
      << "otherJob->status() was not blocked behind slowJob's in-flight "
         "wait(), which holds the instrumented Driver's job mutex";

  ASSERT_FALSE(waitResult.has_value());
  EXPECT_EQ(waitResult.error().code(), ErrorCode::Timeout);
}

// --- Queue position (1.3.3 only) ---

TEST(JobLifecycle, QueuePositionOnAJobNotInQueuedStatusIsBadState) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto position = job->queuePosition();

  ASSERT_FALSE(position.has_value());
  EXPECT_EQ(position.error().code(), ErrorCode::BadState);
}

TEST(JobLifecycle, QueuePositionOnAQueuedJobReturnsThePosition) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(kQueuedShotCount).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto position = job->queuePosition();

  ASSERT_TRUE(position.has_value());
  EXPECT_EQ(*position, 7U);
}

// --- failed and undefined statuses ---

TEST(JobLifecycle, AFailedJobReportsFailed) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(kFailedShotCount).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto status = job->status();
  const auto waited = job->wait(1s);

  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(*status, JobStatus::Failed);
  ASSERT_TRUE(waited.has_value());
  EXPECT_EQ(*waited, JobStatus::Failed);
}

TEST(JobLifecycle, AStatusQdmiDoesNotDefineIsNotSupported) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(kUndefinedStatusShotCount).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto status = job->status();
  const auto waited = job->wait(1s);

  ASSERT_FALSE(status.has_value());
  EXPECT_EQ(status.error().code(), ErrorCode::NotSupported);
  ASSERT_FALSE(waited.has_value());
  EXPECT_EQ(waited.error().code(), ErrorCode::NotSupported);
}

TEST(JobLifecycle, QueuePositionOnNonQdmi133VersionsRefusesWithNotSupported) {
  auto device = openNonQdmi133Device();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->setNumShots(5).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto position = job->queuePosition();

  ASSERT_FALSE(position.has_value());
  EXPECT_EQ(position.error().code(), ErrorCode::NotSupported);
}

// --- JobRequest entry points ---

TEST(JobLifecycle, CreateJobWithRequestProducesAJobEquivalentToTheStagedPath) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  auto job = device->createJob(
      JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                 .payload = sampleQasm2(),
                 .numShots = 5});

  ASSERT_TRUE(job.has_value());
  const auto status = job->status();
  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(*status, JobStatus::Created);

  const auto payload = job->payload();
  ASSERT_TRUE(payload.has_value());
  auto expectedPayload = sampleQasm2();
  expectedPayload.push_back(std::byte{0});
  EXPECT_EQ(*payload, expectedPayload);
  const auto format = job->payloadFormat();
  ASSERT_TRUE(format.has_value());
  EXPECT_EQ(*format, mqss::protocol::v1::CIRCUIT_FORMAT_QASM2);
  const auto shotCount = job->numShots();
  ASSERT_TRUE(shotCount.has_value());
  EXPECT_EQ(*shotCount, 5U);
}

TEST(JobLifecycle, CreateJobWithRequestResultFeedsCreateBatchJob) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job1 = device->createJob(
      JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                 .payload = sampleQasm2(),
                 .numShots = 5});
  auto job2 = device->createJob(
      JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                 .payload = sampleQasm2(),
                 .numShots = 5});
  ASSERT_TRUE(job1.has_value());
  ASSERT_TRUE(job2.has_value());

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
}

TEST(JobLifecycle, SubmitJobWithRequestSubmitsImmediately) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  auto job = device->submitJob(
      JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                 .payload = sampleQasm2(),
                 .numShots = 5});

  ASSERT_TRUE(job.has_value());
  const auto status = job->status();
  ASSERT_TRUE(status.has_value());
  EXPECT_NE(*status, JobStatus::Created);
}

TEST(JobLifecycle, SubmittingASubmitJobResultAgainSurfacesQdmiRejection) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->submitJob(
      JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                 .payload = sampleQasm2(),
                 .numShots = 5});
  ASSERT_TRUE(job.has_value());

  const auto result = job->submit();

  // The Driver rejects the second submit; the library keeps no submitted
  // flag of its own, so the error reflects the Driver's status rather than
  // ErrorCode::BadState.
  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
}

TEST(JobLifecycle, CreateJobWithRequestPropagatesASetPayloadFailure) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto job = device->createJob(
      JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_UNSPECIFIED,
                 .payload = sampleQasm2(),
                 .numShots = 5});

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
}

TEST(JobLifecycle, SubmitJobWithRequestPropagatesASetNumShotsFailure) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto job = device->submitJob(
      JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                 .payload = sampleQasm2(),
                 .numShots = kRejectedNumShotsSentinel});

  ASSERT_FALSE(job.has_value());
  EXPECT_EQ(job.error().code(), ErrorCode::InvalidArgument);
}

// --- The real-Device helpers leave QDMI_CONF as they found it ---

TEST(JobLifecycle, RealDeviceHelpersRestoreQdmiConfAndLoadTheirOwnConfig) {
  for (const char *startingValue : kQdmiConfStartingValues) {
    SCOPED_TRACE(startingValue == nullptr ? "QDMI_CONF unset" : startingValue);
    const ScopedQdmiConf start{startingValue};
    const auto before = currentQdmiConf();
    // 1.3.3, then 1.3.2, then 1.3.3 again. Each Device is released at the
    // end of its iteration, so its Driver unloads and the next open of that
    // Driver reads QDMI_CONF again instead of reusing a live session.
    for (const bool opens133 : {true, false, true}) {
      const char *expectedVersion = opens133 ? "1.3.3" : "1.3.2";
      SCOPED_TRACE(expectedVersion);
      const auto device = opens133 ? openRealDevice() : openNonQdmi133Device();
      EXPECT_EQ(currentQdmiConf(), before);
      ASSERT_TRUE(device.has_value()) << device.error().message();
      const auto version = device->libraryVersion();
      ASSERT_TRUE(version.has_value()) << version.error().message();
      EXPECT_EQ(*version, expectedVersion);
    }
  }
}

} // namespace
