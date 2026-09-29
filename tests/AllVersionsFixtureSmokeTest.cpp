/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Proof, against the real vendored example Driver/Device of every Spec
// Version from 1.2.0 through 1.3.2 -- no test doubles -- that each one loads,
// which needs its exact Spec Version registered, and runs the happy path:
// open, discover, submit, wait, read results. 1.3.3 is left out because its
// Capability answers differ (it supports QueuePosition and Reattachment, for
// example); the 1.3.3 happy-path tests (e.g. JobLifecycleTest.cpp) cover it.

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Capability.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Job.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace std::chrono_literals;
using mqss::submitter::Capability;
using mqss::submitter::Client;
using mqss::submitter::JobStatus;
using mqss::submitter::SessionConfig;
using mqss::submitter::testing::fixtures::kExampleDriverV1_2_0ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_2_0Path;
using mqss::submitter::testing::fixtures::kExampleDriverV1_2_1ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_2_1Path;
using mqss::submitter::testing::fixtures::kExampleDriverV1_2_2ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_2_2Path;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_0ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_0Path;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_1ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_1Path;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2Path;

constexpr const char *kRealDeviceName = "C++ Device with 5 qubits";

struct FixtureVersion {
  std::string_view driverPath;
  std::string_view configPath;
  std::string_view name;
};

class AllVersionsFixtureSmokeTest
    : public testing::TestWithParam<FixtureVersion> {
protected:
  void SetUp() override {
    if (const char *existing = std::getenv("QDMI_CONF"); existing != nullptr) {
      previousQdmiConf_ = existing;
    }
    setenv("QDMI_CONF", GetParam().configPath.data(), 1); // NOLINT
  }

  void TearDown() override {
    if (previousQdmiConf_) {
      setenv("QDMI_CONF", previousQdmiConf_->c_str(), 1); // NOLINT
    } else {
      unsetenv("QDMI_CONF"); // NOLINT
    }
  }

private:
  std::optional<std::string> previousQdmiConf_;
};

std::vector<std::byte> sampleQasm2() {
  static const std::string_view text =
      "OPENQASM 2.0;\ninclude \"qelib1.inc\";\nqreg q[2];\ncreg c[2];\n"
      "cx q[0],q[1];\nmeasure q -> c;\n";
  std::vector<std::byte> bytes(text.size());
  std::ranges::transform(text, bytes.begin(),
                         [](char c) { return static_cast<std::byte>(c); });
  return bytes;
}

TEST_P(AllVersionsFixtureSmokeTest, OpensDiscoversSubmitsWaitsAndReadsResults) {
  Client client;
  auto device = client.openDevice(
      GetParam().driverPath.data(), kRealDeviceName,
      SessionConfig{.token = "all-versions-fixture-smoke-test"}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();

  // The Device must report this case's own Spec Version, so a fixture path
  // wired to another version's build cannot pass for this one.
  std::string expectedVersion{GetParam().name};
  std::ranges::replace(expectedVersion, '_', '.');
  const auto version = device->libraryVersion();
  ASSERT_TRUE(version.has_value()) << version.error().message();
  EXPECT_EQ(*version, expectedVersion);

  const auto sites = device->sites();
  EXPECT_TRUE(sites.has_value());
  const auto operations = device->operationNames();
  EXPECT_TRUE(operations.has_value());

  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->setNumShots(10).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto status = job->wait(5s);
  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(*status, JobStatus::Done);

  const auto counts = job->counts();
  EXPECT_TRUE(counts.has_value());

  EXPECT_FALSE(device->supports(Capability::QueueLength));
  EXPECT_FALSE(device->supports(Capability::QueuePosition));
  EXPECT_FALSE(device->supports(Capability::BatchJobs));
  EXPECT_FALSE(device->supports(Capability::Reattachment));
}

INSTANTIATE_TEST_SUITE_P(
    AllSupportedVersions, AllVersionsFixtureSmokeTest,
    testing::Values(FixtureVersion{kExampleDriverV1_2_0Path,
                                   kExampleDriverV1_2_0ConfigPath, "1_2_0"},
                    FixtureVersion{kExampleDriverV1_2_1Path,
                                   kExampleDriverV1_2_1ConfigPath, "1_2_1"},
                    FixtureVersion{kExampleDriverV1_2_2Path,
                                   kExampleDriverV1_2_2ConfigPath, "1_2_2"},
                    FixtureVersion{kExampleDriverV1_3_0Path,
                                   kExampleDriverV1_3_0ConfigPath, "1_3_0"},
                    FixtureVersion{kExampleDriverV1_3_1Path,
                                   kExampleDriverV1_3_1ConfigPath, "1_3_1"},
                    FixtureVersion{kExampleDriverV1_3_2Path,
                                   kExampleDriverV1_3_2ConfigPath, "1_3_2"}),
    [](const testing::TestParamInfo<FixtureVersion> &info) {
      return std::string(info.param.name);
    });

} // namespace
