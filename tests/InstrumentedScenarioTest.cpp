/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The InstrumentedDriver's scenario control (tests/fixtures/
// InstrumentedScenario.h) and the checked PROGRAM read it makes testable.

#include "fixtures/InstrumentedScenarioControl.h"

#include <cstddef>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <internal/DriverImpl.h>
#include <limits>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <mqss/submitter/Version.h>
#include <optional>
#include <span>
#include <vector>

namespace {

using mqss::submitter::Client;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::SpecVersion;
using mqss::submitter::internal::DriverImpl;
using mqss::submitter::testing::fixtures::InstrumentedScenario;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::scenarioWithDevices;
using mqss::submitter::testing::fixtures::ScopedInstrumentedScenario;

TEST(InstrumentedScenario, SelectsDevicesAndTheirNames) {
  const ScopedInstrumentedScenario scenario{
      scenarioWithDevices("1.3.3", {"alpha", "beta"})};
  ASSERT_TRUE(scenario.loaded());

  const auto driver = DriverImpl::load(kInstrumentedDriverPath);

  ASSERT_TRUE(driver.has_value());
  ASSERT_EQ((*driver)->devices().size(), 2U);
  EXPECT_EQ((*driver)->devices()[0].name, "alpha");
  EXPECT_EQ((*driver)->devices()[1].name, "beta");
}

TEST(InstrumentedScenario, SelectsTheReportedSpecVersion) {
  const ScopedInstrumentedScenario scenario{
      scenarioWithDevices("1.3.0", {"alpha"})};

  const auto driver = DriverImpl::load(kInstrumentedDriverPath);

  ASSERT_TRUE(driver.has_value());
  EXPECT_EQ((*driver)->version(), (SpecVersion{1, 3, 0}));
}

TEST(InstrumentedScenario, MalformedDevicesSizeFailsTheLoad) {
  InstrumentedScenario malformed = scenarioWithDevices("1.3.3", {"alpha"});
  malformed.devicesByteSizeOverride = sizeof(void *) + 1;
  const ScopedInstrumentedScenario scenario{malformed};

  const auto driver = DriverImpl::load(kInstrumentedDriverPath);

  ASSERT_FALSE(driver.has_value());
  EXPECT_EQ(driver.error().code(), ErrorCode::Fatal);
}

TEST(InstrumentedScenario, OversizedProgramSizeIsFatalWithoutASecondQuery) {
  InstrumentedScenario oversized;
  oversized.programByteSizeOverride = std::numeric_limits<std::size_t>::max();
  const ScopedInstrumentedScenario scenario{oversized};
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value());
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());

  const auto payload = job->payload();

  ASSERT_FALSE(payload.has_value());
  EXPECT_EQ(payload.error().code(), ErrorCode::Fatal);
  EXPECT_EQ(scenario.counters().jobProgramQueryCount, 1);
}

TEST(InstrumentedScenario, AcceptsAnEmptyProgramWhenAsked) {
  InstrumentedScenario scenario;
  scenario.acceptsEmptyProgram = true;
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());

  EXPECT_TRUE(job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, {})
                  .has_value());
}

TEST(InstrumentedScenario, CountsFreesAndMembersFreedBeforeTheirBatch) {
  const ScopedInstrumentedScenario installed{InstrumentedScenario{}};
  ASSERT_TRUE(installed.loaded());
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  std::optional<Job> member;
  {
    auto created = device->createJob();
    ASSERT_TRUE(created.has_value());
    member.emplace(std::move(*created));
  }
  std::optional<Job> batch;
  {
    auto created = device->createBatchJob(std::span<const Job>(&*member, 1));
    ASSERT_TRUE(created.has_value()) << created.error().message();
    batch.emplace(std::move(*created));
  }

  member.reset();
  EXPECT_EQ(installed.counters().jobFreeCount, 1);
  EXPECT_EQ(installed.counters().memberFreedBeforeBatchCount, 1);
  batch.reset();
  EXPECT_EQ(installed.counters().jobFreeCount, 2);
  EXPECT_EQ(installed.counters().memberFreedBeforeBatchCount, 1);
}

TEST(InstrumentedScenario, RefusesABatchSubmitWithTheChosenStatus) {
  InstrumentedScenario scenario;
  scenario.batchSubmitStatus = -9; // QDMI_ERROR_NOTSUPPORTED
  const ScopedInstrumentedScenario installed{scenario};
  ASSERT_TRUE(installed.loaded());
  Client client;
  auto device = client.openDevice(kInstrumentedDriverPath,
                                  "Instrumented Fake Device", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto member = device->createJob();
  ASSERT_TRUE(member.has_value());
  auto batch = device->createBatchJob(std::span<const Job>(&*member, 1));
  ASSERT_TRUE(batch.has_value()) << batch.error().message();

  const auto submitted = batch->submit();

  ASSERT_FALSE(submitted.has_value());
  EXPECT_EQ(submitted.error().code(), ErrorCode::NotSupported);
  EXPECT_EQ(installed.counters().jobSubmitCount, 1);
}

} // namespace
