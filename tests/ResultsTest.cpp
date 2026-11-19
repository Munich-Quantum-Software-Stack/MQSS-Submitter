/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Counts and per-Shot records are exercised against both fixtures: the real,
// vendored QDMI v1.3.3 example Driver/Device for the counts/shots cross-check
// (the strongest correctness evidence available without a second,
// independent implementation to compare against), and the hand-written
// InstrumentedDriver double for exact, hand-computed expected values, since
// the real example Device generates its results per bit at random, not from
// the submitted Payload, so they have no known expected distribution. The
// four unimplemented Result forms and the cancel-before-completion case only
// need one fixture each; InstrumentedDriver is used for both, since it can
// force a Job into Running/Canceled deterministically -- the real example
// Device's completion timing is randomized.

#include "fixtures/ScopedQdmiConf.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <expected>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

using namespace std::chrono_literals;
using mqss::submitter::Client;
using mqss::submitter::Counts;
using mqss::submitter::Device;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::JobStatus;
using mqss::submitter::SessionConfig;
using mqss::submitter::testing::fixtures::currentQdmiConf;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::kQdmiConfStartingValues;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

constexpr const char *kRealDeviceName = "C++ Device with 5 qubits";
constexpr const char *kInstrumentedDeviceName = "Instrumented Fake Device";

// InstrumentedDriver.cpp treats this shot count as a behavior switch,
// handing back a Job whose status never advances past Running -- something
// the real example Device's random completion cannot guarantee
// within a bounded test.
constexpr std::uint64_t kNeverCompletingShotCount = 999999;

// InstrumentedDriver.cpp's counts()-length-mismatch fault injection
// sentinels: matching shot counts that make QDMI_job_get_results report
// deliberately unequal-length HIST_KEYS/HIST_VALUES lists.
constexpr std::uint64_t kMismatchMoreKeysThanValuesShotCount = 777777;
constexpr std::uint64_t kMismatchMoreValuesThanKeysShotCount = 666666;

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

std::expected<Device, Error> openRealDevice() {
  // The example Driver reads $QDMI_CONF only while it loads, so the
  // override lasts for this open alone.
  const ScopedQdmiConf scopedConf;
  Client client;
  // The real example Driver only allows the job interface in READWRITE mode,
  // which it grants only for a non-empty TOKEN.
  return client.openDevice(kExampleDriverV133Path, kRealDeviceName,
                           SessionConfig{.token = "results-test"}, {});
}

std::expected<Device, Error> openInstrumentedDevice() {
  Client client;
  return client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName, {},
                           {});
}

// InstrumentedDriver.cpp's kFakeShotPattern, cycled `shotCount` times -- a
// deterministic stand-in for the real example Device's random
// per-Shot results, so the expected counts()/shots() values can be
// hand-computed rather than only cross-checked against each other.
std::vector<std::string> expectedFakeShots(std::uint64_t shotCount) {
  static const std::vector<std::string> pattern = {"00", "01", "00", "11"};
  std::vector<std::string> shots;
  shots.reserve(shotCount);
  for (std::uint64_t i = 0; i < shotCount; ++i) {
    shots.push_back(pattern.at(i % pattern.size()));
  }
  return shots;
}

// --- Counts/shots cross-check (real example Device) ---

TEST(Results, CountsAndShotsCrossCheckOnTheRealExampleDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->setNumShots(10).has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto finalStatus = job->wait(2s);
  ASSERT_TRUE(finalStatus.has_value());
  ASSERT_EQ(*finalStatus, JobStatus::Done);

  const auto shots = job->shots();
  ASSERT_TRUE(shots.has_value());
  EXPECT_EQ(shots->size(), 10U);

  const auto counts = job->counts();
  ASSERT_TRUE(counts.has_value());

  Counts expected;
  for (const auto &shot : *shots) {
    ++expected[shot];
  }
  EXPECT_EQ(*counts, expected)
      << "counts() must match the histogram shots() itself aggregates to";
}

// --- Exact, hand-computed values (InstrumentedDriver) ---

TEST(Results, CountsReturnsTheExactHistogramOnTheInstrumentedDriver) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(8).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto counts = job->counts();

  ASSERT_TRUE(counts.has_value());
  const Counts expected = {{"00", 4}, {"01", 2}, {"11", 2}};
  EXPECT_EQ(*counts, expected);
}

TEST(Results,
     ShotsReturnsPerShotRecordsInSubmissionOrderOnTheInstrumentedDriver) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(8).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto shots = job->shots();

  ASSERT_TRUE(shots.has_value());
  EXPECT_EQ(*shots, expectedFakeShots(8));
}

// --- Unimplemented forms ---

TEST(Results, DeferredResultFormsAreExplicitlyNotSupported) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(8).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());
  const auto denseStatevector = job->denseStatevector();
  ASSERT_FALSE(denseStatevector.has_value());
  EXPECT_EQ(denseStatevector.error().code(), ErrorCode::NotSupported);

  const auto denseProbabilities = job->denseProbabilities();
  ASSERT_FALSE(denseProbabilities.has_value());
  EXPECT_EQ(denseProbabilities.error().code(), ErrorCode::NotSupported);

  const auto sparseStatevector = job->sparseStatevector();
  ASSERT_FALSE(sparseStatevector.has_value());
  EXPECT_EQ(sparseStatevector.error().code(), ErrorCode::NotSupported);

  const auto sparseProbabilities = job->sparseProbabilities();
  ASSERT_FALSE(sparseProbabilities.has_value());
  EXPECT_EQ(sparseProbabilities.error().code(), ErrorCode::NotSupported);
}

// --- A failed/incomplete Job still yields a clean answer, not an
// indistinguishable-from-unqueried one ---

TEST(Results, CountsOnACanceledJobIsAnErrorNotAnEmptyMap) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(kNeverCompletingShotCount).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());
  ASSERT_TRUE(job->cancel().has_value());

  const auto counts = job->counts();
  ASSERT_FALSE(counts.has_value());

  const auto shots = job->shots();
  ASSERT_FALSE(shots.has_value());
}

// --- counts() length mismatch is an error, not a silently truncated map ---

TEST(Results, CountsWithMoreKeysThanValuesIsAFatalErrorNotATruncatedMap) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setNumShots(kMismatchMoreKeysThanValuesShotCount).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto counts = job->counts();

  ASSERT_FALSE(counts.has_value());
  EXPECT_EQ(counts.error().code(), ErrorCode::Fatal);
}

TEST(Results, CountsWithMoreValuesThanKeysIsAFatalErrorNotATruncatedMap) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setNumShots(kMismatchMoreValuesThanKeysShotCount).has_value());
  ASSERT_TRUE(
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, sampleQasm2())
          .has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto counts = job->counts();

  ASSERT_FALSE(counts.has_value());
  EXPECT_EQ(counts.error().code(), ErrorCode::Fatal);
}

// --- The real-Device helper leaves QDMI_CONF as it found it ---

TEST(Results, RealDeviceHelperRestoresQdmiConfAndLoadsItsOwnConfig) {
  for (const char *startingValue : kQdmiConfStartingValues) {
    SCOPED_TRACE(startingValue == nullptr ? "QDMI_CONF unset" : startingValue);
    const ScopedQdmiConf start{startingValue};
    const auto before = currentQdmiConf();

    // Released at the end of the iteration, before the next open.
    const auto device = openRealDevice();

    EXPECT_EQ(currentQdmiConf(), before);
    ASSERT_TRUE(device.has_value()) << device.error().message();
    const auto version = device->libraryVersion();
    ASSERT_TRUE(version.has_value()) << version.error().message();
    EXPECT_EQ(*version, "1.3.3");
  }
}

} // namespace
