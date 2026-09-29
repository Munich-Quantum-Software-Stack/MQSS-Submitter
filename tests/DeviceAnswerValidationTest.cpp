/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Device answers that break QDMI's contract are refused, not passed on.
// Exercised against the InstrumentedDriver double, which reports such
// answers on request; the real example Device never does.

#include "fixtures/InstrumentedScenarioControl.h"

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
#include <string>
#include <utility>
#include <vector>

namespace {

using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::PulseSupportLevel;
using mqss::submitter::testing::fixtures::InstrumentedScenario;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::ScopedInstrumentedScenario;

constexpr const char *kInstrumentedDeviceName = "Instrumented Fake Device";

std::expected<Device, Error> openInstrumentedDevice() {
  Client client;
  return client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName, {},
                           {});
}

// --- couplingMap() ---

InstrumentedScenario couplingMapScenario(std::size_t length) {
  InstrumentedScenario scenario;
  scenario.answersCouplingMap = true;
  scenario.couplingMapLength = length;
  return scenario;
}

class DeviceAnswerValidationOddCouplingMap
    : public testing::TestWithParam<std::size_t> {};

TEST_P(DeviceAnswerValidationOddCouplingMap, IsFatal) {
  const ScopedInstrumentedScenario installed{couplingMapScenario(GetParam())};
  ASSERT_TRUE(installed.loaded());
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto coupling = device->couplingMap();

  ASSERT_FALSE(coupling.has_value());
  EXPECT_EQ(coupling.error().code(), ErrorCode::Fatal);
  EXPECT_NE(coupling.error().message().find("unpaired"), std::string::npos)
      << coupling.error().message();
}

INSTANTIATE_TEST_SUITE_P(OneAndThreeEntries,
                         DeviceAnswerValidationOddCouplingMap,
                         testing::Values(std::size_t{1}, std::size_t{3}));

TEST(DeviceAnswerValidation, EmptyCouplingMapIsEmpty) {
  const ScopedInstrumentedScenario installed{couplingMapScenario(0)};
  ASSERT_TRUE(installed.loaded());
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto coupling = device->couplingMap();

  ASSERT_TRUE(coupling.has_value()) << coupling.error().message();
  EXPECT_TRUE(coupling->empty());
}

TEST(DeviceAnswerValidation, PairedCouplingMapKeepsEveryPair) {
  const ScopedInstrumentedScenario installed{couplingMapScenario(4)};
  ASSERT_TRUE(installed.loaded());
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto coupling = device->couplingMap();

  ASSERT_TRUE(coupling.has_value()) << coupling.error().message();
  const std::vector<std::pair<std::uint64_t, std::uint64_t>> expected{{0, 0},
                                                                      {0, 0}};
  EXPECT_EQ(*coupling, expected);
}

// --- status() ---

InstrumentedScenario statusScenario(int raw) {
  InstrumentedScenario scenario;
  scenario.answersDeviceStatus = true;
  scenario.deviceStatus = raw;
  return scenario;
}

struct StatusCase {
  int raw;
  mqss::protocol::v1::BackendStatus expected;
};

class DeviceAnswerValidationStatusAccepted
    : public testing::TestWithParam<StatusCase> {};

TEST_P(DeviceAnswerValidationStatusAccepted, MapsOntoBackendStatus) {
  const ScopedInstrumentedScenario installed{statusScenario(GetParam().raw)};
  ASSERT_TRUE(installed.loaded());
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto status = device->status();

  ASSERT_TRUE(status.has_value()) << status.error().message();
  EXPECT_EQ(*status, GetParam().expected);
}

INSTANTIATE_TEST_SUITE_P(
    EveryQdmiDeviceStatus, DeviceAnswerValidationStatusAccepted,
    testing::Values(
        StatusCase{0, mqss::protocol::v1::BACKEND_STATUS_OFFLINE},
        StatusCase{1, mqss::protocol::v1::BACKEND_STATUS_IDLE},
        StatusCase{2, mqss::protocol::v1::BACKEND_STATUS_BUSY},
        StatusCase{3, mqss::protocol::v1::BACKEND_STATUS_ERROR},
        StatusCase{4, mqss::protocol::v1::BACKEND_STATUS_MAINTENANCE},
        StatusCase{5, mqss::protocol::v1::BACKEND_STATUS_CALIBRATION}));

class DeviceAnswerValidationStatusRejected
    : public testing::TestWithParam<int> {};

TEST_P(DeviceAnswerValidationStatusRejected, IsNotSupported) {
  const ScopedInstrumentedScenario installed{statusScenario(GetParam())};
  ASSERT_TRUE(installed.loaded());
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto status = device->status();

  ASSERT_FALSE(status.has_value());
  EXPECT_EQ(status.error().code(), ErrorCode::NotSupported);
  EXPECT_NE(status.error().message().find(std::to_string(GetParam())),
            std::string::npos)
      << status.error().message();
}

INSTANTIATE_TEST_SUITE_P(OutsideQdmisRange,
                         DeviceAnswerValidationStatusRejected,
                         testing::Values(-1, 6, std::numeric_limits<int>::max(),
                                         std::numeric_limits<int>::min()));

// --- pulseSupportLevel() ---

InstrumentedScenario pulseScenario(int raw) {
  InstrumentedScenario scenario;
  scenario.answersPulseSupport = true;
  scenario.pulseSupportLevel = raw;
  return scenario;
}

struct PulseCase {
  int raw;
  PulseSupportLevel expected;
};

class DeviceAnswerValidationPulseAccepted
    : public testing::TestWithParam<PulseCase> {};

TEST_P(DeviceAnswerValidationPulseAccepted, MapsOntoPulseSupportLevel) {
  const ScopedInstrumentedScenario installed{pulseScenario(GetParam().raw)};
  ASSERT_TRUE(installed.loaded());
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto level = device->pulseSupportLevel();

  ASSERT_TRUE(level.has_value()) << level.error().message();
  EXPECT_EQ(*level, GetParam().expected);
}

INSTANTIATE_TEST_SUITE_P(
    EveryQdmiPulseSupportLevel, DeviceAnswerValidationPulseAccepted,
    testing::Values(PulseCase{0, PulseSupportLevel::None},
                    PulseCase{1, PulseSupportLevel::Site},
                    PulseCase{2, PulseSupportLevel::Channel},
                    PulseCase{3, PulseSupportLevel::SiteAndChannel}));

class DeviceAnswerValidationPulseRejected : public testing::TestWithParam<int> {
};

TEST_P(DeviceAnswerValidationPulseRejected, IsNotSupported) {
  const ScopedInstrumentedScenario installed{pulseScenario(GetParam())};
  ASSERT_TRUE(installed.loaded());
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto level = device->pulseSupportLevel();

  ASSERT_FALSE(level.has_value());
  EXPECT_EQ(level.error().code(), ErrorCode::NotSupported);
  EXPECT_NE(level.error().message().find(std::to_string(GetParam())),
            std::string::npos)
      << level.error().message();
}

INSTANTIATE_TEST_SUITE_P(OutsideQdmisRange, DeviceAnswerValidationPulseRejected,
                         testing::Values(-1, 4, std::numeric_limits<int>::max(),
                                         std::numeric_limits<int>::min()));

} // namespace
