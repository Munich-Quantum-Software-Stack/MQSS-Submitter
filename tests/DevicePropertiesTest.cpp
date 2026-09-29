/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Exercised against the real, vendored QDMI v1.3.3 example Driver/Device for
// every property it implements, and against the hand-written InstrumentedDriver
// double (tests/fixtures/InstrumentedDriver.cpp) for the properties the real
// example Device leaves unsupported (queue length, a custom property, a
// non-unit length scale factor, and an unrecognised payload format).

#include "fixtures/ScopedQdmiConf.h"

#include <cstdint>
#include <expected>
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
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::PulseSupportLevel;
using mqss::submitter::SpecVersion;
using mqss::submitter::testing::fixtures::currentQdmiConf;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2ConfigPath;
using mqss::submitter::testing::fixtures::kExampleDriverV1_3_2Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::kQdmiConfStartingValues;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

constexpr const char *kRealDeviceName = "C++ Device with 5 qubits";
constexpr const char *kInstrumentedDeviceName = "Instrumented Fake Device";

std::expected<Device, Error> openRealDevice() {
  // The example Driver reads $QDMI_CONF only while it loads, so the
  // override lasts for this open alone.
  const ScopedQdmiConf scopedConf;
  Client client;
  return client.openDevice(kExampleDriverV133Path, kRealDeviceName, {}, {});
}

// A real, non-1.3.3 Device -- proves the QueueLength refusal is decided from
// the version gate itself, not from what a particular Driver happens to
// implement.
std::expected<Device, Error> openNonQdmi133Device() {
  // The example Driver reads $QDMI_CONF only while it loads, so the
  // override lasts for this open alone.
  const ScopedQdmiConf scopedConf{kExampleDriverV1_3_2ConfigPath};
  Client client;
  return client.openDevice(kExampleDriverV1_3_2Path, kRealDeviceName, {}, {});
}

std::expected<Device, Error> openInstrumentedDevice() {
  Client client;
  return client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName, {},
                           {});
}

// --- identity ---

TEST(DeviceProperties, DeviceVersionMatchesTheRealExampleDevicesVersion) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto version = device->deviceVersion();

  ASSERT_TRUE(version.has_value());
  EXPECT_EQ(*version, "0.1.0");
}

TEST(DeviceProperties, LibraryVersionMatchesTheRealExampleDevicesVersion) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto version = device->libraryVersion();

  ASSERT_TRUE(version.has_value());
  EXPECT_EQ(*version, "1.3.3");
}

TEST(DeviceProperties, StatusReportsIdleOnTheFreshlyOpenedRealDevice) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto status = device->status();

  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(*status, mqss::protocol::v1::BACKEND_STATUS_IDLE);
}

// --- topology ---

TEST(DeviceProperties, QubitsNumMatchesTheRealExampleDevicesFiveQubits) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto qubitsNum = device->qubitsNum();

  ASSERT_TRUE(qubitsNum.has_value());
  EXPECT_EQ(*qubitsNum, 5U);
}

TEST(DeviceProperties, SiteCountMatchesTheRealExampleDevicesFiveSites) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto siteCount = device->siteCount();

  ASSERT_TRUE(siteCount.has_value());
  EXPECT_EQ(*siteCount, 5U);
}

TEST(DeviceProperties, OperationNamesMatchesTheRealExampleDevicesOperations) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto names = device->operationNames();

  ASSERT_TRUE(names.has_value());
  const std::vector<std::string> expected{"rx", "ry", "rz", "cx"};
  EXPECT_EQ(*names, expected);
}

TEST(DeviceProperties,
     CouplingMapMatchesTheRealExampleDevicesRingTopologyAsSitePositions) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto couplingMap = device->couplingMap();

  ASSERT_TRUE(couplingMap.has_value());
  const std::vector<std::pair<std::uint64_t, std::uint64_t>> expected{
      {0, 1}, {1, 0}, {1, 2}, {2, 1}, {2, 3},
      {3, 2}, {3, 4}, {4, 3}, {4, 0}, {0, 4}};
  EXPECT_EQ(*couplingMap, expected);
}

// --- operational ---

TEST(DeviceProperties, NeedsCalibrationIsFalseOnTheRealExampleDevice) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto needsCalibration = device->needsCalibration();

  ASSERT_TRUE(needsCalibration.has_value());
  EXPECT_FALSE(*needsCalibration);
}

TEST(DeviceProperties, PulseSupportLevelIsNoneOnTheRealExampleDevice) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto level = device->pulseSupportLevel();

  ASSERT_TRUE(level.has_value());
  EXPECT_EQ(*level, PulseSupportLevel::None);
}

TEST(DeviceProperties,
     QueueLengthOnQdmi133ReturnsTheRealQueueLengthFromTheInstrumentedDriver) {
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto queueLength = device->queueLength();

  ASSERT_TRUE(queueLength.has_value());
  EXPECT_EQ(*queueLength, 3U);
}

// The real example Device does not implement QUEUELENGTH (the Driver answers
// QDMI_ERROR_NOTSUPPORTED), so on 1.3.3 queueLength() still refuses cleanly.
TEST(DeviceProperties,
     QueueLengthOnQdmi133RefusesCleanlyWhenTheDriverDoesNotImplementIt) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto queueLength = device->queueLength();

  ASSERT_FALSE(queueLength.has_value());
  EXPECT_EQ(queueLength.error().code(), ErrorCode::NotSupported);
}

TEST(DeviceProperties, QueueLengthOnNonQdmi133VersionsRefusesWithNotSupported) {
  const auto device = openNonQdmi133Device();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto queueLength = device->queueLength();

  ASSERT_FALSE(queueLength.has_value());
  EXPECT_EQ(queueLength.error().code(), ErrorCode::NotSupported);
}

TEST(DeviceProperties, SupportsQueueLengthMatchesDirectQueryOnQdmi133) {
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  EXPECT_TRUE(device->supports(Capability::QueueLength));
  EXPECT_TRUE(device->queueLength().has_value());
}

// --- units & scaling ---

TEST(DeviceProperties, LengthUnitMatchesTheRealExampleDevice) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto unit = device->lengthUnit();

  ASSERT_TRUE(unit.has_value());
  EXPECT_EQ(*unit, "um");
}

TEST(DeviceProperties, LengthScaleFactorIsUnitOnTheRealExampleDevice) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto scaleFactor = device->lengthScaleFactor();

  ASSERT_TRUE(scaleFactor.has_value());
  EXPECT_DOUBLE_EQ(*scaleFactor, 1.0);
}

TEST(DeviceProperties, DurationUnitMatchesTheRealExampleDevice) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto unit = device->durationUnit();

  ASSERT_TRUE(unit.has_value());
  EXPECT_EQ(*unit, "us");
}

// The real example Device's duration scale factor is
// non-unit (0.001), so this confirms the scaling itself, not just
// the pass-through.
TEST(DeviceProperties,
     DurationScaleFactorIsGenuinelyNonUnitOnTheRealExampleDevice) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto scaleFactor = device->durationScaleFactor();

  ASSERT_TRUE(scaleFactor.has_value());
  EXPECT_DOUBLE_EQ(*scaleFactor, 0.001);
}

// A property with a non-unit scale factor round-trips both as a raw value and
// as a scaled value with its unit. The real example Device never reports
// MINATOMDISTANCE, so this uses the InstrumentedDriver's injected property.
TEST(DeviceProperties,
     MinAtomDistanceRoundTripsRawAndScaledWithUnitOnTheInstrumentedDriver) {
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto minAtomDistance = device->minAtomDistance();

  ASSERT_TRUE(minAtomDistance.has_value());
  EXPECT_DOUBLE_EQ(minAtomDistance->raw(), 500.0);
  EXPECT_DOUBLE_EQ(minAtomDistance->scaled(), 5.0);
  EXPECT_EQ(minAtomDistance->unit(), "um");
}

TEST(DeviceProperties, MinAtomDistanceOnTheRealExampleDeviceIsNotSupported) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto minAtomDistance = device->minAtomDistance();

  ASSERT_FALSE(minAtomDistance.has_value());
  EXPECT_EQ(minAtomDistance.error().code(), ErrorCode::NotSupported);
}

// --- supported payload formats ---

TEST(DeviceProperties,
     SupportedPayloadFormatsMatchesTheRealExampleDevicesFormats) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto formats = device->supportedPayloadFormats();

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
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto formats = device->supportedPayloadFormats();

  ASSERT_TRUE(formats.has_value());
  const std::vector<mqss::protocol::v1::CircuitFormat> expected{
      mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
      mqss::protocol::v1::CIRCUIT_FORMAT_UNSPECIFIED};
  EXPECT_EQ(*formats, expected);
}

// --- generic custom-property read ---

TEST(DeviceProperties, CustomProperty1ReadsADoubleFromTheInstrumentedDriver) {
  const auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto custom = device->customProperty<double>(1);

  ASSERT_TRUE(custom.has_value());
  EXPECT_DOUBLE_EQ(*custom, 2.5);
}

// --- supports() ---

TEST(
    DeviceProperties,
    SupportsQueueLengthIsFalseOnANonQdmi133VersionDecidedFromDeviceProperties) {
  const auto device = openNonQdmi133Device();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  EXPECT_FALSE(device->supports(Capability::QueueLength));
}

TEST(DeviceProperties, SupportsReportsEveryCapabilityQdmi133Has) {
  const auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  EXPECT_TRUE(device->supports(Capability::QueuePosition));
  EXPECT_FALSE(device->supports(Capability::BatchJobs));
  EXPECT_TRUE(device->supports(Capability::Reattachment));
}

// --- The real-Device helpers leave QDMI_CONF as they found it ---

TEST(DeviceProperties, RealDeviceHelpersRestoreQdmiConfAndLoadTheirOwnConfig) {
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
