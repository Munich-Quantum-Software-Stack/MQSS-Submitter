/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Exercised against the real, vendored QDMI v1.3.3 example Driver/Device's
// Sites and its "cx" Operation, which happens to make both a Site metric
// (T1) and an Operation metric (duration) round-trip through a genuinely
// non-unit duration scale factor (0.001) -- no fabricated data needed for
// core scaling requirement. The InstrumentedDriver double
// (tests/fixtures/InstrumentedDriver.cpp) only stands in for
// meanShuttlingSpeed's composite length/duration scaling, which the real
// example Device never implements.

#include "fixtures/ScopedQdmiConf.h"

#include <cstdint>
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
using mqss::submitter::ErrorCode;
using mqss::submitter::Operation;
using mqss::submitter::Site;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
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

Device openInstrumentedDevice() {
  static Client client;
  auto result = client.openDevice(kInstrumentedDriverPath,
                                  kInstrumentedDeviceName, {}, {});
  return std::move(*result);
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
  Device device = openRealDevice();

  const auto sites = device.sites();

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
  Device device = openRealDevice();
  auto sites = device.sites();
  ASSERT_TRUE(sites.has_value());

  const auto t1 = (*sites)[0].t1();

  ASSERT_TRUE(t1.has_value());
  EXPECT_DOUBLE_EQ(t1->raw(), 1000000.0);
  EXPECT_DOUBLE_EQ(t1->scaled(), 1000.0);
  EXPECT_EQ(t1->unit(), "us");
}

TEST(SiteProperties,
     T2RoundTripsRawAndScaledWithTheRealDevicesNonUnitDurationScaleFactor) {
  Device device = openRealDevice();
  auto sites = device.sites();
  ASSERT_TRUE(sites.has_value());

  const auto t2 = (*sites)[0].t2();

  ASSERT_TRUE(t2.has_value());
  EXPECT_DOUBLE_EQ(t2->raw(), 100000000.0);
  EXPECT_DOUBLE_EQ(t2->scaled(), 100000.0);
  EXPECT_EQ(t2->unit(), "us");
}

TEST(SiteProperties, ModuleIndexIsPresentAndZeroOnTheRealDevice) {
  Device device = openRealDevice();
  auto sites = device.sites();
  ASSERT_TRUE(sites.has_value());

  const auto moduleIndex = (*sites)[0].moduleIndex();

  ASSERT_TRUE(moduleIndex.has_value());
  EXPECT_EQ(*moduleIndex, 0U);
}

// Core: the real example Device never reports NAME for its Sites, so
// this is a normal, absent outcome -- not an Error.
TEST(SiteProperties, NameIsAbsentOnTheRealDeviceWhichDoesNotReportIt) {
  Device device = openRealDevice();
  auto sites = device.sites();
  ASSERT_TRUE(sites.has_value());

  const auto name = (*sites)[0].name();

  EXPECT_FALSE(name.has_value());
}

TEST(SiteProperties, XyzCoordinatesAreAbsentOnTheRealDevice) {
  Device device = openRealDevice();
  auto sites = device.sites();
  ASSERT_TRUE(sites.has_value());

  EXPECT_FALSE((*sites)[0].xCoordinate().has_value());
  EXPECT_FALSE((*sites)[0].yCoordinate().has_value());
  EXPECT_FALSE((*sites)[0].zCoordinate().has_value());
}

TEST(SiteProperties, IsZoneIsAbsentOnTheRealDevice) {
  Device device = openRealDevice();
  auto sites = device.sites();
  ASSERT_TRUE(sites.has_value());

  EXPECT_FALSE((*sites)[0].isZone().has_value());
}

TEST(SiteProperties, XyzExtentsAreAbsentOnTheRealDevice) {
  Device device = openRealDevice();
  auto sites = device.sites();
  ASSERT_TRUE(sites.has_value());

  EXPECT_FALSE((*sites)[0].xExtent().has_value());
  EXPECT_FALSE((*sites)[0].yExtent().has_value());
  EXPECT_FALSE((*sites)[0].zExtent().has_value());
}

TEST(SiteProperties, SubmoduleIndexIsAbsentOnTheRealDevice) {
  Device device = openRealDevice();
  auto sites = device.sites();
  ASSERT_TRUE(sites.has_value());

  EXPECT_FALSE((*sites)[0].submoduleIndex().has_value());
}

// --- Operation properties ---

TEST(OperationProperties,
     OperationsReturnsTheRealDevicesFourOperationsNamedInOrder) {
  Device device = openRealDevice();

  const auto operations = device.operations();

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
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

  const auto siteAgnostic = cx.name();
  const auto withSites = cx.name(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  ASSERT_TRUE(withSites.has_value());
  EXPECT_EQ(*siteAgnostic, "cx");
  EXPECT_EQ(*withSites, "cx");
}

TEST(OperationProperties, IsZonedIsFalseRegardlessOfSiteSet) {
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

  const auto siteAgnostic = cx.isZoned();
  const auto withSites = cx.isZoned(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  ASSERT_TRUE(withSites.has_value());
  EXPECT_FALSE(*siteAgnostic);
  EXPECT_FALSE(*withSites);
}

TEST(OperationProperties, ParametersNumIsZeroRegardlessOfSiteSet) {
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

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
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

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
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

  const auto siteAgnostic = cx.operandSiteCount();
  const auto withSites = cx.operandSiteCount(pair);

  ASSERT_TRUE(siteAgnostic.has_value());
  EXPECT_EQ(*siteAgnostic, 2U);
  ASSERT_FALSE(withSites.has_value());
  EXPECT_EQ(withSites.error().code(), ErrorCode::NotSupported);
}

// Core, direction two: the real Device only reports FIDELITY for a
// specific Site pair -- confirming both calls go through the same accessor.
TEST(OperationProperties,
     FidelityIsOnlyAvailableForASpecificSiteSetOnTheRealDevice) {
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

  const auto siteAgnostic = cx.fidelity();
  const auto withSites = cx.fidelity(pair);

  ASSERT_FALSE(siteAgnostic.has_value());
  EXPECT_EQ(siteAgnostic.error().code(), ErrorCode::NotSupported);
  ASSERT_TRUE(withSites.has_value());
  EXPECT_DOUBLE_EQ(*withSites, 0.99);
}

TEST(OperationProperties,
     SitesPropertyReturnsTheCouplingMapRegardlessOfSiteSet) {
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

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
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

  const auto siteAgnostic = cx.interactionRadius();
  const auto withSites = cx.interactionRadius(pair);

  ASSERT_FALSE(siteAgnostic.has_value());
  EXPECT_EQ(siteAgnostic.error().code(), ErrorCode::NotSupported);
  ASSERT_FALSE(withSites.has_value());
  EXPECT_EQ(withSites.error().code(), ErrorCode::NotSupported);
}

TEST(OperationProperties, BlockingRadiusIsNotSupportedOnTheRealDevice) {
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

  const auto siteAgnostic = cx.blockingRadius();
  const auto withSites = cx.blockingRadius(pair);

  ASSERT_FALSE(siteAgnostic.has_value());
  EXPECT_EQ(siteAgnostic.error().code(), ErrorCode::NotSupported);
  ASSERT_FALSE(withSites.has_value());
  EXPECT_EQ(withSites.error().code(), ErrorCode::NotSupported);
}

TEST(OperationProperties, IdlingFidelityIsNotSupportedOnTheRealDevice) {
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];
  const auto pair = firstCouplingMapSitePair(device);

  const auto siteAgnostic = cx.idlingFidelity();
  const auto withSites = cx.idlingFidelity(pair);

  ASSERT_FALSE(siteAgnostic.has_value());
  EXPECT_EQ(siteAgnostic.error().code(), ErrorCode::NotSupported);
  ASSERT_FALSE(withSites.has_value());
  EXPECT_EQ(withSites.error().code(), ErrorCode::NotSupported);
}

TEST(OperationProperties, MeanShuttlingSpeedIsNotSupportedOnTheRealDevice) {
  Device device = openRealDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  const Operation &cx = (*operations)[3];

  const auto speed = cx.meanShuttlingSpeed();

  ASSERT_FALSE(speed.has_value());
  EXPECT_EQ(speed.error().code(), ErrorCode::NotSupported);
}

// Core deliverable: mean shuttling speed's composite
// length-scale/duration-scale formula round-trips correctly. The real
// example Device never reports this property, so this exercises the
// InstrumentedDriver's injected Operation instead (DevicePropertiesTest.cpp's
// own precedent for MINATOMDISTANCE).
TEST(
    OperationProperties,
    MeanShuttlingSpeedRoundTripsRawAndScaledWithACompositeUnitOnTheInstrumentedDriver) {
  Device device = openInstrumentedDevice();
  auto operations = device.operations();
  ASSERT_TRUE(operations.has_value());
  ASSERT_EQ(operations->size(), 1U);

  const auto speed = (*operations)[0].meanShuttlingSpeed();

  ASSERT_TRUE(speed.has_value());
  EXPECT_DOUBLE_EQ(speed->raw(), 250.0);
  EXPECT_DOUBLE_EQ(speed->scaled(), 2.5);
  EXPECT_EQ(speed->unit(), "um/us");
}

} // namespace
