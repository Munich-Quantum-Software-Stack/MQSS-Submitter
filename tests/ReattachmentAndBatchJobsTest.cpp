/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Re-attachment and batch job tests.
//
// Exercised against the InstrumentedDriver double rather than the real,
// vendored QDMI v1.3.3 example Driver/Device: the real example Device's
// `device_session_retrieve_device_job_by_id` is an unconditional
// `QDMI_ERROR_NOTSUPPORTED` stub, and its `device_job_set_parameter` rejects
// `QDMI_PROGRAM_FORMAT_BATCHJOB` outright (its program format allow-list only
// covers QASM2/QIRBASESTRING/QIRBASEMODULE/CALIBRATION) -- it is not a
// conforming fixture for either feature. ("verified against
// headers, not inferred"), the header's documented contract wins over that
// gap, so both happy paths below use the same double JobLifecycleTest.cpp
// already established for what the real example Device cannot exercise.

#include "fixtures/ScopedQdmiConf.h"

#include <algorithm>
#include <dlfcn.h>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::JobStatus;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

Device openInstrumentedDevice() {
  static Client client;
  auto result = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  return std::move(*result);
}

Device openNonQdmi133Device() {
  static const ScopedQdmiConf scopedConf{kExampleDriverV1_3_2ConfigPath};
  static Client client;
  auto result = client.openDevice(kExampleDriverV1_3_2Path,
                                  "C++ Device with 5 qubits", {}, {});
  return std::move(*result);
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

// Mirrors InstrumentedDriver.cpp's `Counters` layout up through the two
// job-related counters this file needs -- same self-contained
// dlopen/dlsym accessor pattern DriverImplTest.cpp already uses.
struct InstrumentedDriverCounters {
  int sessionAllocCount;
  int sessionSetParameterCount;
  int sessionInitCount;
  int sessionFreeCount;
  int driverInitCount;
  int driverShutdownCount;
  bool sessionWasFreedBeforeShutdown;
  int jobSetParameterCount;
  int jobSubmitCount;
};

InstrumentedDriverCounters instrumentedDriverCounters() {
  void *handle =
      dlopen(kInstrumentedDriverPath, RTLD_NOW | RTLD_NOLOAD); // NOLINT
  if (handle == nullptr) {
    return InstrumentedDriverCounters{};
  }
  using CountersFn = const InstrumentedDriverCounters *(*)();
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto getCounters = reinterpret_cast<CountersFn>(
      dlsym(handle, "mqss_test_instrumented_driver_counters"));
  const InstrumentedDriverCounters result = *getCounters();
  dlclose(handle);
  return result;
}

// --- Re-attachment ---

TEST(ReattachmentAndBatchJobs,
     RetrievedJobReportsSameIdStatusAndEchoedFieldsAsTheOriginal) {
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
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

  const auto retrieved = device.retrieveJob(*id);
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
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto id = job->id();
  ASSERT_TRUE(id.has_value());
  auto retrieved = device.retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value());

  const int before = instrumentedDriverCounters().jobSetParameterCount;
  const auto result = retrieved->setPayload(
      mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
  EXPECT_EQ(instrumentedDriverCounters().jobSetParameterCount, before)
      << "setPayload on a retrieved job must never reach QDMI_job_"
         "set_parameter";
}

TEST(ReattachmentAndBatchJobs,
     SetNumShotsOnARetrievedJobIsBadStateWithoutCallingQdmi) {
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto id = job->id();
  ASSERT_TRUE(id.has_value());
  auto retrieved = device.retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value());

  const int before = instrumentedDriverCounters().jobSetParameterCount;
  const auto result = retrieved->setNumShots(5);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
  EXPECT_EQ(instrumentedDriverCounters().jobSetParameterCount, before)
      << "setNumShots on a retrieved job must never reach QDMI_job_"
         "set_parameter";
}

TEST(ReattachmentAndBatchJobs,
     SubmitOnARetrievedJobIsBadStateWithoutCallingQdmi) {
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto id = job->id();
  ASSERT_TRUE(id.has_value());
  auto retrieved = device.retrieveJob(*id);
  ASSERT_TRUE(retrieved.has_value());

  const int before = instrumentedDriverCounters().jobSubmitCount;
  const auto result = retrieved->submit();

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
  EXPECT_EQ(instrumentedDriverCounters().jobSubmitCount, before)
      << "submit on a retrieved job must never reach QDMI_job_submit";
}

TEST(ReattachmentAndBatchJobs,
     RetrieveJobOnNonQdmi133VersionsRefusesWithNotSupported) {
  Device device = openNonQdmi133Device();

  const auto result = device.retrieveJob("any-id");

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotSupported);
}

// --- Batch jobs ---

TEST(ReattachmentAndBatchJobs,
     BatchJobSubmitsEachConstituentJobIndependentlyQueryable) {
  Device device = openInstrumentedDevice();
  auto job1 = device.createJob();
  auto job2 = device.createJob();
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

  auto batch = device.createBatchJob(members);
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
  Device device = openInstrumentedDevice();
  auto job1 = device.createJob();
  auto job2 = device.createJob();
  ASSERT_TRUE(job1.has_value());
  ASSERT_TRUE(job2.has_value());
  ASSERT_TRUE(job1->submit().has_value());

  std::vector<Job> members;
  members.push_back(std::move(*job1));
  members.push_back(std::move(*job2));

  auto batch = device.createBatchJob(members);
  ASSERT_TRUE(batch.has_value());

  const auto result = batch->submit();

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::BadState);
}

} // namespace
