/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Exercised against the real, vendored QDMI v1.3.3 example Driver/Device's
// Sites and its "cx" Operation. Both a Site metric (T1) and an Operation
// metric (duration) round-trip through its non-unit duration scale factor
// (0.001), so the scaling needs no fabricated data. The InstrumentedDriver
// double (tests/fixtures/InstrumentedDriver.cpp) only stands in for what the
// real example Device never implements: a Site's coordinates/extents, and
// meanShuttlingSpeed's composite length/duration scaling.

#include "fixtures/ScopedQdmiConf.h"

#include <cstdint>
#include <expected>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Operation.h>
#include <mqss/submitter/Site.h>
#include <string>
#include <utility>
#include <vector>

namespace {

using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::Operation;
using mqss::submitter::Site;
using mqss::submitter::testing::fixtures::currentQdmiConf;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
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

std::expected<Device, Error> openInstrumentedDevice() {
  Client client;
  return client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName, {},
                           {});
}

// The real example Device's cx Operation applies to the same (from, to)
// pairs as its coupling map: {0,1} has fidelity 0.99.
std::vector<Site> firstCouplingMapSitePair(Device &device) {
  auto sites = device.sites();
  std::vector<Site> pair;
  pair.push_back(std::move((*sites)[0]));
  pair.push_back(std::move((*sites)[1]));
  return pair;
}

// --- Site properties ---

TEST(SiteProperties, SitesReturnsFiveSitesIndexedZeroToFourOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto sites = device->sites();

  ASSERT_TRUE(sites.has_value());
  ASSERT_EQ(sites->size(), 5U);
  for (std::size_t i = 0; i < sites->size(); ++i) {
    const auto index = (*sites)[i].index();
    ASSERT_TRUE(index.has_value());
    EXPECT_EQ(*index, i);
  }
}

TEST(SiteProperties,
     T1RoundTripsRawAndScaledWithTheRealDevicesNonUnitDurationScaleFactor) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());

  const auto t1 = (*sites)[0].t1();

  ASSERT_TRUE(t1.has_value());
  EXPECT_DOUBLE_EQ(t1->raw(), 1000000.0);
  EXPECT_DOUBLE_EQ(t1->scaled(), 1000.0);
  EXPECT_EQ(t1->unit(), "us");
}

TEST(SiteProperties,
     T2RoundTripsRawAndScaledWithTheRealDevicesNonUnitDurationScaleFactor) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());

  const auto t2 = (*sites)[0].t2();

  ASSERT_TRUE(t2.has_value());
  EXPECT_DOUBLE_EQ(t2->raw(), 100000000.0);
  EXPECT_DOUBLE_EQ(t2->scaled(), 100000.0);
  EXPECT_EQ(t2->unit(), "us");
}

TEST(SiteProperties, ModuleIndexIsPresentAndZeroOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());

  const auto moduleIndex = (*sites)[0].moduleIndex();

  ASSERT_TRUE(moduleIndex.has_value());
  EXPECT_EQ(*moduleIndex, 0U);
}

// The real example Device never reports NAME for its Sites, so this is a
// normal, absent outcome -- not an Error.
TEST(SiteProperties, NameIsAbsentOnTheRealDeviceWhichDoesNotReportIt) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());

  const auto name = (*sites)[0].name();

  EXPECT_FALSE(name.has_value());
}

TEST(SiteProperties, XyzCoordinatesAreAbsentOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());

  EXPECT_FALSE((*sites)[0].xCoordinate().has_value());
  EXPECT_FALSE((*sites)[0].yCoordinate().has_value());
  EXPECT_FALSE((*sites)[0].zCoordinate().has_value());
}

TEST(SiteProperties, IsZoneIsAbsentOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());

  EXPECT_FALSE((*sites)[0].isZone().has_value());
}

TEST(SiteProperties, XyzExtentsAreAbsentOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());

  EXPECT_FALSE((*sites)[0].xExtent().has_value());
  EXPECT_FALSE((*sites)[0].yExtent().has_value());
  EXPECT_FALSE((*sites)[0].zExtent().has_value());
}

TEST(SiteProperties, SubmoduleIndexIsAbsentOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());

  EXPECT_FALSE((*sites)[0].submoduleIndex().has_value());
}

// The real example Device reports no coordinates or extents, so these
// exercise the InstrumentedDriver's injected Site instead: a negative
// coordinate proves the signed wire type survives, and both must pick up the
// Device's length (not duration) scale factor and unit.
TEST(
    SiteProperties,
    NegativeXCoordinateRoundTripsThroughTheLengthScaleOnTheInstrumentedDriver) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());
  ASSERT_EQ(sites->size(), 1U);

  const auto xCoordinate = (*sites)[0].xCoordinate();

  ASSERT_TRUE(xCoordinate.has_value());
  EXPECT_DOUBLE_EQ(xCoordinate->raw(), -40.0);
  EXPECT_DOUBLE_EQ(xCoordinate->scaled(), -0.4);
  EXPECT_EQ(xCoordinate->unit(), "um");
}

TEST(SiteProperties,
     XExtentRoundTripsThroughTheLengthScaleOnTheInstrumentedDriver) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto sites = device->sites();
  ASSERT_TRUE(sites.has_value());
  ASSERT_EQ(sites->size(), 1U);

  const auto xExtent = (*sites)[0].xExtent();

  ASSERT_TRUE(xExtent.has_value());
  EXPECT_DOUBLE_EQ(xExtent->raw(), 30.0);
  EXPECT_DOUBLE_EQ(xExtent->scaled(), 0.3);
  EXPECT_EQ(xExtent->unit(), "um");
}

// --- Operation properties ---

TEST(OperationProperties,
     OperationsReturnsTheRealDevicesFourOperationsNamedInOrder) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto operations = device->operations();

  ASSERT_TRUE(operations.has_value());
  ASSERT_EQ(operations->size(), 4U);
  const std::vector<std::string> expected{"rx", "ry", "rz", "cx"};
  for (std::size_t i = 0; i < operations->size(); ++i) {
    const auto name = (*operations)[i].name();
    ASSERT_TRUE(name.has_value());
    EXPECT_EQ(*name, expected[i]);
  }
}

TEST(OperationProperties, NameIsCxRegardlessOfSiteSet) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.name();
  const auto withSites = cx.name(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  ASSERT_TRUE(withSites.has_value());
  EXPECT_EQ(*siteAgnostic, "cx");
  EXPECT_EQ(*withSites, "cx");
}

TEST(OperationProperties, IsZonedIsFalseRegardlessOfSiteSet) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.isZoned();
  const auto withSites = cx.isZoned(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  ASSERT_TRUE(withSites.has_value());
  EXPECT_FALSE(*siteAgnostic);
  EXPECT_FALSE(*withSites);
}

TEST(OperationProperties, ParametersNumIsZeroRegardlessOfSiteSet) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.parametersNum();
  const auto withSites = cx.parametersNum(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  ASSERT_TRUE(withSites.has_value());
  EXPECT_EQ(*siteAgnostic, 0U);
  EXPECT_EQ(*withSites, 0U);
}

TEST(
    OperationProperties,
    DurationRoundTripsRawAndScaledWithTheRealDevicesNonUnitDurationScaleFactorRegardlessOfSiteSet) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.duration();
  const auto withSites = cx.duration(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  ASSERT_TRUE(withSites.has_value());
  EXPECT_DOUBLE_EQ(siteAgnostic->raw(), 100.0);
  EXPECT_DOUBLE_EQ(siteAgnostic->scaled(), 0.1);
  EXPECT_EQ(siteAgnostic->unit(), "us");
  EXPECT_DOUBLE_EQ(withSites->raw(), 100.0);
  EXPECT_DOUBLE_EQ(withSites->scaled(), 0.1);
  EXPECT_EQ(withSites->unit(), "us");
}

// The real Device only reports QUBITSNUM site-agnostically.
TEST(OperationProperties,
     OperandSiteCountIsOnlyAvailableSiteAgnosticallyOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.operandSiteCount();
  const auto withSites = cx.operandSiteCount(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  EXPECT_EQ(*siteAgnostic, 2U);
  ASSERT_FALSE(withSites.has_value());
  EXPECT_EQ(withSites.error().code(), ErrorCode::NotSupported);
}

// The converse: the real Device only reports FIDELITY for a specific Site
// pair -- confirming both calls go through the same accessor.
TEST(OperationProperties,
     FidelityIsOnlyAvailableForASpecificSiteSetOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.fidelity();
  const auto withSites = cx.fidelity(pair);

  ASSERT_FALSE(siteAgnostic.has_value());
  EXPECT_EQ(siteAgnostic.error().code(), ErrorCode::NotSupported);
  ASSERT_TRUE(withSites.has_value());
  EXPECT_DOUBLE_EQ(*withSites, 0.99);
}

TEST(OperationProperties,
     SitesPropertyReturnsTheCouplingMapRegardlessOfSiteSet) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.sites();
  const auto withSites = cx.sites(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  ASSERT_TRUE(withSites.has_value());
  ASSERT_EQ(siteAgnostic->size(), 20U);
  ASSERT_EQ(withSites->size(), 20U);
  ASSERT_TRUE((*siteAgnostic)[0].index().has_value());
  ASSERT_TRUE((*siteAgnostic)[1].index().has_value());
  EXPECT_EQ(*(*siteAgnostic)[0].index(), 0U);
  EXPECT_EQ(*(*siteAgnostic)[1].index(), 1U);
}

TEST(OperationProperties, InteractionRadiusIsNotSupportedOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.interactionRadius();
  const auto withSites = cx.interactionRadius(pair);

  ASSERT_FALSE(siteAgnostic.has_value());
  EXPECT_EQ(siteAgnostic.error().code(), ErrorCode::NotSupported);
  ASSERT_FALSE(withSites.has_value());
  EXPECT_EQ(withSites.error().code(), ErrorCode::NotSupported);
}

TEST(OperationProperties, BlockingRadiusIsNotSupportedOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.blockingRadius();
  const auto withSites = cx.blockingRadius(pair);

  ASSERT_FALSE(siteAgnostic.has_value());
  EXPECT_EQ(siteAgnostic.error().code(), ErrorCode::NotSupported);
  ASSERT_FALSE(withSites.has_value());
  EXPECT_EQ(withSites.error().code(), ErrorCode::NotSupported);
}

TEST(OperationProperties, IdlingFidelityIsNotSupportedOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(*device);

  const auto siteAgnostic = cx.idlingFidelity();
  const auto withSites = cx.idlingFidelity(pair);

  ASSERT_FALSE(siteAgnostic.has_value());
  EXPECT_EQ(siteAgnostic.error().code(), ErrorCode::NotSupported);
  ASSERT_FALSE(withSites.has_value());
  EXPECT_EQ(withSites.error().code(), ErrorCode::NotSupported);
}

TEST(OperationProperties, MeanShuttlingSpeedIsNotSupportedOnTheRealDevice) {
  auto device = openRealDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];

  const auto speed = cx.meanShuttlingSpeed();

  ASSERT_FALSE(speed.has_value());
  EXPECT_EQ(speed.error().code(), ErrorCode::NotSupported);
}

// Mean shuttling speed, whose scale combines the length and duration scale
// factors, round-trips correctly. The real example Device never reports this
// property, so this uses the InstrumentedDriver's injected Operation, as
// DevicePropertiesTest.cpp does for MINATOMDISTANCE.
TEST(
    OperationProperties,
    MeanShuttlingSpeedRoundTripsRawAndScaledWithACompositeUnitOnTheInstrumentedDriver) {
  auto device = openInstrumentedDevice();
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto operations = device->operations();
  ASSERT_TRUE(operations.has_value());
  ASSERT_EQ(operations->size(), 1U);

  const auto speed = (*operations)[0].meanShuttlingSpeed();

  ASSERT_TRUE(speed.has_value());
  EXPECT_DOUBLE_EQ(speed->raw(), 250.0);
  EXPECT_DOUBLE_EQ(speed->scaled(), 2.5);
  EXPECT_EQ(speed->unit(), "um/us");
}

// --- The real-Device helper leaves QDMI_CONF as it found it ---

TEST(SiteProperties, RealDeviceHelperRestoresQdmiConfAndLoadsItsOwnConfig) {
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
