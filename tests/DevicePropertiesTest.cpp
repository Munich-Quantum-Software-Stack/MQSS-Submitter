/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Exercised against the real, vendored QDMI v1.3.3
// example Driver/Device for every property it actually implements, and
// against the hand-written InstrumentedDriver double (tests/fixtures/
// InstrumentedDriver.cpp) for the properties the real example Device leaves
// unsupported (queue length, a custom property, a non-unit length scale
// factor, and an unrecognised payload format).

#include "fixtures/ScopedQdmiConf.h"

#include <cstdint>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Capability.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Version.h>
#include <string>
#include <utility>
#include <vector>

namespace {

using mqss::submitter::Capability;
using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::DeviceConfig;
using mqss::submitter::ErrorCode;
using mqss::submitter::PulseSupportLevel;
using mqss::submitter::SpecVersion;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

constexpr const char *kRealDeviceName = "C++ Device with 5 qubits";
constexpr const char *kInstrumentedDeviceName = "Instrumented Fake Device";

Device openRealDevice() {
  static const ScopedQdmiConf scopedConf;
  static Client client;
  auto result =
      client.openDevice(kExampleDriverV133Path, kRealDeviceName, {}, {});
  return std::move(*result);
}

// A real, non-1.3.3 Device -- proves the QueueLength refusal is decided from
// the version gate itself, not from what a particular Driver happens to
// implement.
Device openNonQdmi133Device() {
  static const ScopedQdmiConf scopedConf{kExampleDriverV1_3_2ConfigPath};
  static Client client;
  auto result =
      client.openDevice(kExampleDriverV1_3_2Path, kRealDeviceName, {}, {});
  return std::move(*result);
}

Device openInstrumentedDevice() {
  static Client client;
  auto result = client.openDevice(kInstrumentedDriverPath,
                                  kInstrumentedDeviceName, {}, {});
  return std::move(*result);
}

// --- identity ---

TEST(DeviceProperties, DeviceVersionMatchesTheRealExampleDevicesVersion) {
  const Device device = openRealDevice();

  const auto version = device.deviceVersion();

  ASSERT_TRUE(version.has_value());
  EXPECT_EQ(*version, "0.1.0");
}

TEST(DeviceProperties, LibraryVersionMatchesTheRealExampleDevicesVersion) {
  const Device device = openRealDevice();

  const auto version = device.libraryVersion();

  ASSERT_TRUE(version.has_value());
  EXPECT_EQ(*version, "1.3.3");
}

TEST(DeviceProperties, StatusReportsIdleOnTheFreshlyOpenedRealDevice) {
  const Device device = openRealDevice();

  const auto status = device.status();

  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(*status, mqss::protocol::v1::BACKEND_STATUS_IDLE);
}

// --- topology ---

TEST(DeviceProperties, QubitsNumMatchesTheRealExampleDevicesFiveQubits) {
  const Device device = openRealDevice();

  const auto qubitsNum = device.qubitsNum();

  ASSERT_TRUE(qubitsNum.has_value());
  EXPECT_EQ(*qubitsNum, 5U);
}

TEST(DeviceProperties, SiteCountMatchesTheRealExampleDevicesFiveSites) {
  const Device device = openRealDevice();

  const auto siteCount = device.siteCount();

  ASSERT_TRUE(siteCount.has_value());
  EXPECT_EQ(*siteCount, 5U);
}

TEST(DeviceProperties, OperationNamesMatchesTheRealExampleDevicesOperations) {
  const Device device = openRealDevice();

  const auto names = device.operationNames();

  ASSERT_TRUE(names.has_value());
  const std::vector<std::string> expected{"rx", "ry", "rz", "cx"};
  EXPECT_EQ(*names, expected);
}

TEST(DeviceProperties,
     CouplingMapMatchesTheRealExampleDevicesRingTopologyAsSitePositions) {
  const Device device = openRealDevice();

  const auto couplingMap = device.couplingMap();

  ASSERT_TRUE(couplingMap.has_value());
  const std::vector<std::pair<std::uint64_t, std::uint64_t>> expected{
      {0, 1}, {1, 0}, {1, 2}, {2, 1}, {2, 3},
      {3, 2}, {3, 4}, {4, 3}, {4, 0}, {0, 4}};
  EXPECT_EQ(*couplingMap, expected);
}

// --- operational ---

TEST(DeviceProperties, NeedsCalibrationIsFalseOnTheRealExampleDevice) {
  const Device device = openRealDevice();

  const auto needsCalibration = device.needsCalibration();

  ASSERT_TRUE(needsCalibration.has_value());
  EXPECT_FALSE(*needsCalibration);
}

TEST(DeviceProperties, PulseSupportLevelIsNoneOnTheRealExampleDevice) {
  const Device device = openRealDevice();

  const auto level = device.pulseSupportLevel();

  ASSERT_TRUE(level.has_value());
  EXPECT_EQ(*level, PulseSupportLevel::None);
}

TEST(DeviceProperties,
     QueueLengthOnQdmi133ReturnsTheRealQueueLengthFromTheInstrumentedDriver) {
  const Device device = openInstrumentedDevice();

  const auto queueLength = device.queueLength();

  ASSERT_TRUE(queueLength.has_value());
  EXPECT_EQ(*queueLength, 3U);
}

// The real example Device does not implement QUEUELENGTH itself (it is
// genuinely QDMI_ERROR_NOTSUPPORTED at the Driver level), which doubles as
// this task's only available exercise of the "refuses cleanly" path since
// only a 1.3.3 fixture exists so far (plan's explicit allowance).
TEST(DeviceProperties,
     QueueLengthOnQdmi133RefusesCleanlyWhenTheDriverDoesNotImplementIt) {
  const Device device = openRealDevice();

  const auto queueLength = device.queueLength();

  ASSERT_FALSE(queueLength.has_value());
  EXPECT_EQ(queueLength.error().code(), ErrorCode::NotSupported);
}

TEST(DeviceProperties, QueueLengthOnNonQdmi133VersionsRefusesWithNotSupported) {
  const Device device = openNonQdmi133Device();

  const auto queueLength = device.queueLength();

  ASSERT_FALSE(queueLength.has_value());
  EXPECT_EQ(queueLength.error().code(), ErrorCode::NotSupported);
}

TEST(DeviceProperties, SupportsQueueLengthMatchesDirectQueryOnQdmi133) {
  const Device device = openInstrumentedDevice();

  EXPECT_TRUE(device.supports(Capability::QueueLength));
  EXPECT_TRUE(device.queueLength().has_value());
}

// --- units & scaling ---

TEST(DeviceProperties, LengthUnitMatchesTheRealExampleDevice) {
  const Device device = openRealDevice();

  const auto unit = device.lengthUnit();

  ASSERT_TRUE(unit.has_value());
  EXPECT_EQ(*unit, "um");
}

TEST(DeviceProperties, LengthScaleFactorIsUnitOnTheRealExampleDevice) {
  const Device device = openRealDevice();

  const auto scaleFactor = device.lengthScaleFactor();

  ASSERT_TRUE(scaleFactor.has_value());
  EXPECT_DOUBLE_EQ(*scaleFactor, 1.0);
}

TEST(DeviceProperties, DurationUnitMatchesTheRealExampleDevice) {
  const Device device = openRealDevice();

  const auto unit = device.durationUnit();

  ASSERT_TRUE(unit.has_value());
  EXPECT_EQ(*unit, "us");
}

// The real example Device's duration scale factor is
// genuinely non-unit (0.001), so this confirms the scaling itself, not just
// the pass-through.
TEST(DeviceProperties,
     DurationScaleFactorIsGenuinelyNonUnitOnTheRealExampleDevice) {
  const Device device = openRealDevice();

  const auto scaleFactor = device.durationScaleFactor();

  ASSERT_TRUE(scaleFactor.has_value());
  EXPECT_DOUBLE_EQ(*scaleFactor, 0.001);
}

// Core deliverable: a property with a genuinely non-unit scale
// factor round-trips correctly as both raw and scaled+unit-tagged. The real
// example Device never reports MINATOMDISTANCE, so this exercises the
// InstrumentedDriver's injected property instead (plan's own precedent).
TEST(DeviceProperties,
     MinAtomDistanceRoundTripsRawAndScaledWithUnitOnTheInstrumentedDriver) {
  const Device device = openInstrumentedDevice();

  const auto minAtomDistance = device.minAtomDistance();

  ASSERT_TRUE(minAtomDistance.has_value());
  EXPECT_DOUBLE_EQ(minAtomDistance->raw(), 500.0);
  EXPECT_DOUBLE_EQ(minAtomDistance->scaled(), 5.0);
  EXPECT_EQ(minAtomDistance->unit(), "um");
}

TEST(DeviceProperties, MinAtomDistanceOnTheRealExampleDeviceIsNotSupported) {
  const Device device = openRealDevice();

  const auto minAtomDistance = device.minAtomDistance();

  ASSERT_FALSE(minAtomDistance.has_value());
  EXPECT_EQ(minAtomDistance.error().code(), ErrorCode::NotSupported);
}

// --- supported payload formats ---

TEST(DeviceProperties,
     SupportedPayloadFormatsMatchesTheRealExampleDevicesFormats) {
  const Device device = openRealDevice();

  const auto formats = device.supportedPayloadFormats();

  ASSERT_TRUE(formats.has_value());
  const std::vector<mqss::protocol::v1::CircuitFormat> expected{
      mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
      mqss::protocol::v1::CIRCUIT_FORMAT_QIRBASESTRING,
      mqss::protocol::v1::CIRCUIT_FORMAT_QIRBASEMODULE,
      mqss::protocol::v1::CIRCUIT_FORMAT_CALIBRATION};
  EXPECT_EQ(*formats, expected);
}

TEST(DeviceProperties,
     AnUnrecognisedPayloadFormatSurfacesAsUnspecifiedWithoutDroppingTheRest) {
  const Device device = openInstrumentedDevice();

  const auto formats = device.supportedPayloadFormats();

  ASSERT_TRUE(formats.has_value());
  const std::vector<mqss::protocol::v1::CircuitFormat> expected{
      mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
      mqss::protocol::v1::CIRCUIT_FORMAT_UNSPECIFIED};
  EXPECT_EQ(*formats, expected);
}

// --- generic custom-property read ---

TEST(DeviceProperties, CustomProperty1ReadsADoubleFromTheInstrumentedDriver) {
  const Device device = openInstrumentedDevice();

  const auto custom = device.customProperty<double>(1);

  ASSERT_TRUE(custom.has_value());
  EXPECT_DOUBLE_EQ(*custom, 2.5);
}

// --- supports() ---

TEST(
    DeviceProperties,
    SupportsQueueLengthIsFalseOnANonQdmi133VersionDecidedFromDeviceProperties) {
  const Device device = openNonQdmi133Device();

  EXPECT_FALSE(device.supports(Capability::QueueLength));
}

TEST(DeviceProperties, SupportsReportsEveryCapabilityQdmi133Has) {
  const Device device = openRealDevice();

  EXPECT_TRUE(device.supports(Capability::QueuePosition));
  EXPECT_TRUE(device.supports(Capability::BatchJobs));
  EXPECT_TRUE(device.supports(Capability::Reattachment));
}

} // namespace
