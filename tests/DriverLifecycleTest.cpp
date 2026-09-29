/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Driver load/unload and Device::name() are exercised against the real,
// vendored QDMI v1.3.3 example Driver and example Device -- no test doubles
// for the happy path. Cases that need to assert on internal call counts
// (e.g. how many times a QDMI entry point was invoked) use the
// InstrumentedDriver double instead, since the real example Driver has no
// way to expose those counts.

#include "fixtures/ScopedQdmiConf.h"
#include "fixtures/ScopedTempPath.h"

#include <filesystem>
#include <fstream>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/submitter/Client.h>

namespace {

using mqss::submitter::Client;
using mqss::submitter::DeviceConfig;
using mqss::submitter::ErrorCode;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;
using mqss::submitter::testing::fixtures::ScopedTempPath;

constexpr const char *kRealDeviceName = "C++ Device with 5 qubits";

TEST(DriverLifecycle, OpenDeviceAgainstTheRealDriverReturnsItsReportedName) {
  const ScopedQdmiConf scopedConf;
  Client client;

  const auto result =
      client.openDevice(kExampleDriverV133Path, kRealDeviceName, {}, {});

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->name(), kRealDeviceName);
}

TEST(DriverLifecycle, OpenDeviceRoundTripsACallerSuppliedDeviceId) {
  const ScopedQdmiConf scopedConf;
  Client client;

  const auto result =
      client.openDevice(kExampleDriverV133Path, kRealDeviceName, {},
                        DeviceConfig{.deviceId = "caller-chosen-id"});

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->name(), kRealDeviceName);
  EXPECT_EQ(result->deviceId(), "caller-chosen-id");
}

TEST(DriverLifecycle, OpeningAnUnknownDeviceNameIsRefused) {
  const ScopedQdmiConf scopedConf;
  Client client;

  const auto result =
      client.openDevice(kExampleDriverV133Path, "no such device", {}, {});

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotFound);
}

// Opening a path that exists but is not a valid shared library is
// refused with a specific ErrorCode, distinct from the not-found case
// (Client.LoadDriverOnNonexistentPathReturnsLibNotFound, HandlesTest.cpp).
TEST(DriverLifecycle,
     LoadingAnExistingNonLibraryFileIsRefusedDistinctFromNotFound) {
  const ScopedTempPath garbage{
      std::filesystem::temp_directory_path() /
      "mqss-submitter-driver-lifecycle-test-garbage.txt"};
  {
    std::ofstream file(garbage.path());
    file << "not a shared library";
  }
  Client client;

  const auto result = client.loadDriver(garbage.path(), {});

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(result.error().code(), ErrorCode::LibNotFound);
}

// Just confirms the generated path resolves to a real, loadable file -- the
// full behavioral proof is AllVersionsFixtureSmokeTest.cpp for 1.2.0 through
// 1.3.2, and the 1.3.3 happy-path tests (e.g. JobLifecycleTest.cpp) for 1.3.3.
TEST(DriverLifecycle, RealExampleFixtureExistsForEveryVersion1_2_0) {
  std::ifstream file(
      mqss::submitter::testing::fixtures::kExampleDriverV1_2_0Path);
  EXPECT_TRUE(file.good());
}

TEST(DriverLifecycle, RealExampleFixtureExistsForEveryVersion1_2_1) {
  std::ifstream file(
      mqss::submitter::testing::fixtures::kExampleDriverV1_2_1Path);
  EXPECT_TRUE(file.good());
}

TEST(DriverLifecycle, RealExampleFixtureExistsForEveryVersion1_2_2) {
  std::ifstream file(
      mqss::submitter::testing::fixtures::kExampleDriverV1_2_2Path);
  EXPECT_TRUE(file.good());
}

TEST(DriverLifecycle, RealExampleFixtureExistsForEveryVersion1_3_0) {
  std::ifstream file(
      mqss::submitter::testing::fixtures::kExampleDriverV1_3_0Path);
  EXPECT_TRUE(file.good());
}

TEST(DriverLifecycle, RealExampleFixtureExistsForEveryVersion1_3_1) {
  std::ifstream file(
      mqss::submitter::testing::fixtures::kExampleDriverV1_3_1Path);
  EXPECT_TRUE(file.good());
}

TEST(DriverLifecycle, RealExampleFixtureExistsForEveryVersion1_3_2) {
  std::ifstream file(
      mqss::submitter::testing::fixtures::kExampleDriverV1_3_2Path);
  EXPECT_TRUE(file.good());
}

TEST(DriverLifecycle, RealExampleFixtureExistsForEveryVersion1_3_3) {
  std::ifstream file(
      mqss::submitter::testing::fixtures::kExampleDriverV1_3_3Path);
  EXPECT_TRUE(file.good());
}

} // namespace
