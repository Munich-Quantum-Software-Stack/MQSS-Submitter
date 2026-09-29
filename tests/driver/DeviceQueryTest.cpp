/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// QDMI_device_query_*: CHILDDEVICES answered from the Driver's own cache,
// everything else forwarded to the Device's own device session.

#include "DriverTestSupport.h"

#include <array>
#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

const std::string Multicore = MQSS_TEST_MULTICORE_PATH;
const std::string Example = MQSS_TEST_EXAMPLE_DEVICE_PATH;

std::vector<QDMI_Device> childDevices(const ClientApi &api,
                                      QDMI_Device device) {
  std::size_t bytes = 0;
  EXPECT_EQ(api.deviceQueryDeviceProperty(
                device, QDMI_DEVICE_PROPERTY_CHILDDEVICES, 0, nullptr, &bytes),
            QDMI_SUCCESS);
  std::vector<QDMI_Device> children(bytes / sizeof(QDMI_Device));
  EXPECT_EQ(api.deviceQueryDeviceProperty(device,
                                          QDMI_DEVICE_PROPERTY_CHILDDEVICES,
                                          bytes, children.data(), nullptr),
            QDMI_SUCCESS);
  return children;
}

TEST(DeviceQuery, DevicesAreTheParentThenItsChildren) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  std::vector<std::string> names;
  for (QDMI_Device device : session.devices()) {
    names.push_back(deviceName(driver.api(), device));
  }
  EXPECT_EQ(names, (std::vector<std::string>{"mc", "mc-core-0", "mc-core-1"}));
}

TEST(DeviceQuery, ChildDevicesOfTheParentAreTheNextDevices) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  const auto devices = session.devices();
  ASSERT_EQ(devices.size(), 3U);
  const auto children = childDevices(driver.api(), devices[0]);
  EXPECT_EQ(children, (std::vector<QDMI_Device>{devices[1], devices[2]}));
  EXPECT_EQ(childDevices(driver.api(), devices[0]), children);
}

TEST(DeviceQuery, ChildDevicesFollowsQdmiQueryRules) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  const QDMI_Device parent = session.devices().front();
  std::size_t bytes = 0;
  ASSERT_EQ(driver.api().deviceQueryDeviceProperty(
                parent, QDMI_DEVICE_PROPERTY_CHILDDEVICES, 0, nullptr, &bytes),
            QDMI_SUCCESS);
  EXPECT_EQ(bytes, 2 * sizeof(QDMI_Device));
  std::array<QDMI_Device, 1> tooSmall{};
  EXPECT_EQ(driver.api().deviceQueryDeviceProperty(
                parent, QDMI_DEVICE_PROPERTY_CHILDDEVICES, sizeof(tooSmall),
                tooSmall.data(), nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(tooSmall[0], nullptr);
}

TEST(DeviceQuery, ChildDevicesOfAChildIsNotSupported) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  std::size_t bytes = 0;
  EXPECT_EQ(driver.api().deviceQueryDeviceProperty(
                session.devices()[1], QDMI_DEVICE_PROPERTY_CHILDDEVICES, 0,
                nullptr, &bytes),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST(DeviceQuery, ChildDevicesOfADeviceWithoutChildrenIsNotSupported) {
  const MulticoreControl mc;
  mc.setChildDevicesMode(MC_CHILDREN_EMPTY);
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  std::size_t bytes = 0;
  EXPECT_EQ(driver.api().deviceQueryDeviceProperty(
                session.devices()[0], QDMI_DEVICE_PROPERTY_CHILDDEVICES, 0,
                nullptr, &bytes),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST(DeviceQuery, UpstreamExampleDeviceAppearsAlone) {
  // The example device refuses a session without a token.
  const TempConfig config(configLine(Example, "CXX", "TOKEN=example"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  const auto devices = session.devices();
  ASSERT_EQ(devices.size(), 1U);
  EXPECT_FALSE(deviceName(driver.api(), devices[0]).empty());
  std::size_t bytes = 0;
  EXPECT_EQ(
      driver.api().deviceQueryDeviceProperty(
          devices[0], QDMI_DEVICE_PROPERTY_CHILDDEVICES, 0, nullptr, &bytes),
      QDMI_ERROR_NOTSUPPORTED);
}

TEST(DeviceQuery, ForwardedStatusIsReturnedUnchanged) {
  const MulticoreControl mc;
  mc.inject(MC_OP_QUERY_DEVICE_PROPERTY, QDMI_DEVICE_PROPERTY_NAME, 0, 1,
            QDMI_WARN_GENERAL);
  mc.inject(MC_OP_QUERY_DEVICE_PROPERTY, QDMI_DEVICE_PROPERTY_NAME,
            kMulticoreTargetParent, 1, QDMI_ERROR_PERMISSIONDENIED);
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  const auto devices = session.devices();
  std::array<char, 16> name{};
  EXPECT_EQ(driver.api().deviceQueryDeviceProperty(
                devices[1], QDMI_DEVICE_PROPERTY_NAME, name.size(), name.data(),
                nullptr),
            QDMI_WARN_GENERAL);
  EXPECT_EQ(std::string(name.data()), "mc-core-0");
  EXPECT_EQ(driver.api().deviceQueryDeviceProperty(
                devices[0], QDMI_DEVICE_PROPERTY_NAME, name.size(), name.data(),
                nullptr),
            QDMI_ERROR_PERMISSIONDENIED);
}

TEST(DeviceQuery, SiteAndOperationQueriesReachTheDevicesOwnSession) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  const auto devices = session.devices();
  std::size_t bytes = 0;
  EXPECT_EQ(driver.api().deviceQuerySiteProperty(devices[2], nullptr,
                                                 QDMI_SITE_PROPERTY_INDEX, 0,
                                                 nullptr, &bytes),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(driver.api().deviceQueryOperationProperty(
                devices[1], nullptr, 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_NAME, 0, nullptr, &bytes),
            QDMI_ERROR_NOTSUPPORTED);
  const auto events = mc.events();
  EXPECT_EQ(countOf(events, "query_site_property 3"), 1U);
  EXPECT_EQ(countOf(events, "query_operation_property 2"), 1U);
}

TEST(DeviceQuery, NullDeviceIsInvalidArgument) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  std::size_t bytes = 0;
  EXPECT_EQ(driver.api().deviceQueryDeviceProperty(
                nullptr, QDMI_DEVICE_PROPERTY_NAME, 0, nullptr, &bytes),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(driver.api().deviceQuerySiteProperty(
                nullptr, nullptr, QDMI_SITE_PROPERTY_INDEX, 0, nullptr, &bytes),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(driver.api().deviceQueryOperationProperty(
                nullptr, nullptr, 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_NAME, 0, nullptr, &bytes),
            QDMI_ERROR_INVALIDARGUMENT);
}

} // namespace
} // namespace mqss::qdmi_driver::testing
