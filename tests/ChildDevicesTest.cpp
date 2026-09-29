/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Public Child Device API: Device::children() and Client::openDevice on Child
// Devices.

#include "fixtures/InstrumentedScenarioControl.h"
#include "fixtures/ScopedQdmiConf.h"

#include <expected>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::DeviceConfig;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::testing::fixtures::kChildForeign;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::scenarioWithDevices;
using mqss::submitter::testing::fixtures::ScopedInstrumentedScenario;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;
using mqss::submitter::testing::fixtures::setChildren;

std::expected<Device, Error> openInstrumented(std::string_view name,
                                              const DeviceConfig &config = {}) {
  Client client;
  return client.openDevice(kInstrumentedDriverPath, name, {}, config);
}

std::vector<std::string> namesOf(const std::vector<Device> &devices) {
  std::vector<std::string> names;
  for (const auto &device : devices) {
    names.emplace_back(device.name());
  }
  return names;
}

TEST(ChildDevices, BeforeSpecVersion1_3_1ChildrenIsNotSupportedWithoutAQuery) {
  auto scenario = scenarioWithDevices("1.3.0", {"mc"});
  const ScopedInstrumentedScenario installed{scenario};
  const auto device = openInstrumented("mc");
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto children = device->children();

  ASSERT_FALSE(children.has_value());
  EXPECT_EQ(children.error().code(), ErrorCode::NotSupported);
  EXPECT_EQ(installed.counters().childDevicesQueryCount, 0);
}

TEST(ChildDevices, ChildrenComeInTheDriversOrderWithNameAsDeviceId) {
  auto scenario = scenarioWithDevices("1.3.1", {"mc", "core-a", "core-b"});
  setChildren(scenario, 0, {2, 1});
  const ScopedInstrumentedScenario installed{scenario};
  const auto device = openInstrumented("mc");
  ASSERT_TRUE(device.has_value()) << device.error().message();

  const auto children = device->children();

  ASSERT_TRUE(children.has_value());
  EXPECT_EQ(namesOf(*children), (std::vector<std::string>{"core-b", "core-a"}));
  EXPECT_EQ((*children)[0].deviceId(), "core-b");
  const auto grandchildren = (*children)[0].children();
  ASSERT_TRUE(grandchildren.has_value());
  EXPECT_TRUE(grandchildren->empty());
}

TEST(ChildDevices, RepeatedChildrenCallsMakeNoNewQuery) {
  auto scenario = scenarioWithDevices("1.3.3", {"mc", "core-0"});
  setChildren(scenario, 0, {1});
  const ScopedInstrumentedScenario installed{scenario};
  const auto device = openInstrumented("mc");
  ASSERT_TRUE(device.has_value()) << device.error().message();
  const int queriesAfterLoad = installed.counters().childDevicesQueryCount;

  ASSERT_TRUE(device->children().has_value());
  ASSERT_TRUE(device->children().has_value());

  EXPECT_EQ(installed.counters().childDevicesQueryCount, queriesAfterLoad);
}

TEST(ChildDevices, AStoredErrorIsReturned) {
  auto failing = scenarioWithDevices("1.3.3", {"mc", "core-0"});
  setChildren(failing, 0, {1});
  failing.children.at(0).firstCallStatus = -8;
  {
    const ScopedInstrumentedScenario installed{failing};
    const auto device = openInstrumented("mc");
    ASSERT_TRUE(device.has_value()) << device.error().message();
    const auto children = device->children();
    ASSERT_FALSE(children.has_value());
    EXPECT_EQ(children.error().code(), ErrorCode::PermissionDenied);
  }
  auto broken = scenarioWithDevices("1.3.3", {"mc"});
  setChildren(broken, 0, {kChildForeign});
  {
    const ScopedInstrumentedScenario installed{broken};
    const auto device = openInstrumented("mc");
    ASSERT_TRUE(device.has_value()) << device.error().message();
    const auto children = device->children();
    ASSERT_FALSE(children.has_value());
    EXPECT_EQ(children.error().code(), ErrorCode::NotSupported);
    EXPECT_NE(children.error().message().find("Child Device rule"),
              std::string::npos);
  }
}

TEST(ChildDevices, OpenDeviceFindsAChildByName) {
  auto scenario = scenarioWithDevices("1.3.3", {"mc", "core-0", "core-1"});
  setChildren(scenario, 0, {1, 2});
  const ScopedInstrumentedScenario installed{scenario};

  const auto child = openInstrumented("core-1");
  ASSERT_TRUE(child.has_value()) << child.error().message();

  EXPECT_EQ(child->name(), "core-1");
  EXPECT_EQ(child->deviceId(), "core-1");
  EXPECT_TRUE(child->createJob().has_value());
}

TEST(ChildDevices, OpenDevicePrefersATopLevelDeviceOverSameNamedChildren) {
  auto scenario =
      scenarioWithDevices("1.3.3", {"planqc-qdmi-device", "planqc-qdmi-device",
                                    "planqc-qdmi-device"});
  setChildren(scenario, 0, {1, 2});
  const ScopedInstrumentedScenario installed{scenario};

  const auto device = openInstrumented("planqc-qdmi-device");
  ASSERT_TRUE(device.has_value()) << device.error().message();

  EXPECT_EQ(device->name(), "planqc-qdmi-device");
  EXPECT_EQ(device->deviceId(), "planqc-qdmi-device");
  const auto children = device->children();
  ASSERT_TRUE(children.has_value()) << children.error().message();
  EXPECT_EQ(
      namesOf(*children),
      (std::vector<std::string>{"planqc-qdmi-device", "planqc-qdmi-device"}));
}

TEST(ChildDevices, OpenDeviceKeepsTheDeviceIdOverrideForAChild) {
  auto scenario = scenarioWithDevices("1.3.3", {"mc", "core-0"});
  setChildren(scenario, 0, {1});
  const ScopedInstrumentedScenario installed{scenario};

  const auto child =
      openInstrumented("core-0", DeviceConfig{.deviceId = "my-core"});
  ASSERT_TRUE(child.has_value()) << child.error().message();

  EXPECT_EQ(child->name(), "core-0");
  EXPECT_EQ(child->deviceId(), "my-core");
}

TEST(ChildDevices, OpenDeviceWithAnAmbiguousNameIsInvalidArgument) {
  const ScopedInstrumentedScenario installed{
      scenarioWithDevices("1.3.3", {"twin", "twin"})};
  Client client;

  const auto device =
      client.openDevice(kInstrumentedDriverPath, "twin", {}, {});

  ASSERT_FALSE(device.has_value());
  EXPECT_EQ(device.error().code(), ErrorCode::InvalidArgument);
}

struct ExampleDriver {
  const char *driverPath;
  const char *configPath;
};

class ChildDevicesUpstreamExample
    : public ::testing::TestWithParam<ExampleDriver> {};

TEST_P(ChildDevicesUpstreamExample, ReportsOneTopLevelDeviceWithNoChildren) {
  const ScopedQdmiConf conf{GetParam().configPath};
  Client client;
  auto driver = client.loadDriver(GetParam().driverPath, {});
  ASSERT_TRUE(driver.has_value());

  const auto devices = driver->devices();

  ASSERT_EQ(devices.size(), 1U);
  const auto children = devices.front().children();
  ASSERT_TRUE(children.has_value());
  EXPECT_TRUE(children->empty());
}

INSTANTIATE_TEST_SUITE_P(
    Versions, ChildDevicesUpstreamExample,
    ::testing::Values(
        ExampleDriver{
            mqss::submitter::testing::fixtures::kExampleDriverV1_3_1Path,
            mqss::submitter::testing::fixtures::kExampleDriverV1_3_1ConfigPath},
        ExampleDriver{
            mqss::submitter::testing::fixtures::kExampleDriverV1_3_2Path,
            mqss::submitter::testing::fixtures::kExampleDriverV1_3_2ConfigPath},
        ExampleDriver{
            mqss::submitter::testing::fixtures::kExampleDriverV1_3_3Path,
            mqss::submitter::testing::fixtures::
                kExampleDriverV1_3_3ConfigPath}));

} // namespace
