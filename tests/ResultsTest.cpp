/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Counts and per-Shot records are exercised against both
// fixtures: the real, vendored QDMI v1.3.3 example Driver/Device for the
// counts/shots cross-check (the strongest correctness evidence available
// without a second, independent implementation to compare against), and
// the hand-written InstrumentedDriver double
// for exact, hand-computed expected values, since the real example Device's
// results are generated per-bit at random (not derived from the submitted
// program at all) and so have no independently known expected distribution.
// The four deferred forms and the cancel-before-completion case
// only need one fixture each; InstrumentedDriver is used for both,
// since it can force a Job into Running/Canceled deterministically -- the
// real example Device's completion timing is randomized.

#include "fixtures/ScopedQdmiConf.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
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
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::JobStatus;
using mqss::submitter::SessionConfig;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

constexpr const char *kRealDeviceName = "C++ Device with 5 qubits";
constexpr const char *kInstrumentedDeviceName = "Instrumented Fake Device";

// InstrumentedDriver.cpp treats this shot count as a behavior switch,
// handing back a Job whose status never advances past Running -- something
// the real example Device's genuinely random completion cannot guarantee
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

Device openRealDevice() {
  static const ScopedQdmiConf scopedConf;
  static Client client;
  // The real example Driver only allows the job interface in READWRITE mode,
  // which it grants only for a non-empty TOKEN.
  auto result = client.openDevice(kExampleDriverV133Path, kRealDeviceName,
                                  SessionConfig{.token = "results-test"}, {});
  return std::move(*result);
}

Device openInstrumentedDevice() {
  static Client client;
  auto result = client.openDevice(kInstrumentedDriverPath,
                                  kInstrumentedDeviceName, {}, {});
  return std::move(*result);
}

// InstrumentedDriver.cpp's kFakeShotPattern, cycled `shotCount` times -- a
// deterministic stand-in for the real example Device's genuinely random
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
  Device device = openRealDevice();
  auto job = device.createJob();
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
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(8).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto counts = job->counts();

  ASSERT_TRUE(counts.has_value());
  const Counts expected = {{"00", 4}, {"01", 2}, {"11", 2}};
  EXPECT_EQ(*counts, expected);
}

TEST(Results,
     ShotsReturnsPerShotRecordsInSubmissionOrderOnTheInstrumentedDriver) {
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(8).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto shots = job->shots();

  ASSERT_TRUE(shots.has_value());
  EXPECT_EQ(*shots, expectedFakeShots(8));
}

// --- Deferred forms ---

TEST(Results, DeferredResultFormsAreExplicitlyNotSupported) {
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(8).has_value());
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
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(job->setNumShots(kNeverCompletingShotCount).has_value());
  ASSERT_TRUE(job->submit().has_value());
  ASSERT_TRUE(job->cancel().has_value());

  const auto counts = job->counts();
  ASSERT_FALSE(counts.has_value());

  const auto shots = job->shots();
  ASSERT_FALSE(shots.has_value());
}

// --- counts() length mismatch is an error, not a silently truncated map ---

TEST(Results, CountsWithMoreKeysThanValuesIsAFatalErrorNotATruncatedMap) {
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setNumShots(kMismatchMoreKeysThanValuesShotCount).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto counts = job->counts();

  ASSERT_FALSE(counts.has_value());
  EXPECT_EQ(counts.error().code(), ErrorCode::Fatal);
}

TEST(Results, CountsWithMoreValuesThanKeysIsAFatalErrorNotATruncatedMap) {
  Device device = openInstrumentedDevice();
  auto job = device.createJob();
  ASSERT_TRUE(job.has_value());
  ASSERT_TRUE(
      job->setNumShots(kMismatchMoreValuesThanKeysShotCount).has_value());
  ASSERT_TRUE(job->submit().has_value());

  const auto counts = job->counts();

  ASSERT_FALSE(counts.has_value());
  EXPECT_EQ(counts.error().code(), ErrorCode::Fatal);
}

} // namespace
