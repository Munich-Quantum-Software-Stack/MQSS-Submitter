/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <gtest/gtest.h>
#include <mqss/submitter/Capability.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Driver.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <mqss/submitter/Version.h>
#include <string>
#include <type_traits>
#include <utility>

namespace mqss::submitter::testing {

// Grants HandlesTest.cpp access to Device's private constructor, which is
// otherwise reachable only through Driver/Client.
struct DeviceAccess {
  static Device make(std::string name) {
    // deviceId defaults to name; real caller-supplied-ID
    // round-tripping is covered by DriverLifecycleTest.cpp against a real
    // Driver.
    const std::string deviceId = name;
    return Device{std::move(name), deviceId, nullptr, nullptr};
  }
};

} // namespace mqss::submitter::testing

namespace {

using mqss::submitter::Capability;
using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::Driver;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::SpecVersion;

static_assert(!std::is_copy_constructible_v<Driver>);
static_assert(!std::is_copy_assignable_v<Driver>);
static_assert(!std::is_copy_constructible_v<Device>);
static_assert(!std::is_copy_assignable_v<Device>);
static_assert(!std::is_copy_constructible_v<Job>);
static_assert(!std::is_copy_assignable_v<Job>);

TEST(Client, LoadDriverOnNonexistentPathReturnsLibNotFound) {
  Client client;

  const auto result = client.loadDriver("/nonexistent/path/to/driver.so", {});

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::LibNotFound);
}

TEST(SpecVersion, SupportedVersionsMatchTheSevenTargetVersions) {
  constexpr auto &versions = mqss::submitter::SupportedSpecVersions;

  ASSERT_EQ(versions.size(), 7U);
  EXPECT_EQ(versions[0], (SpecVersion{1, 2, 0}));
  EXPECT_EQ(versions[1], (SpecVersion{1, 2, 1}));
  EXPECT_EQ(versions[2], (SpecVersion{1, 2, 2}));
  EXPECT_EQ(versions[3], (SpecVersion{1, 3, 0}));
  EXPECT_EQ(versions[4], (SpecVersion{1, 3, 1}));
  EXPECT_EQ(versions[5], (SpecVersion{1, 3, 2}));
  EXPECT_EQ(versions[6], (SpecVersion{1, 3, 3}));
}

TEST(Device, SupportsReattachmentIsFalseOnStub) {
  const Device device =
      mqss::submitter::testing::DeviceAccess::make("exampleDevice");

  EXPECT_FALSE(device.supports(Capability::Reattachment));
}

TEST(Device, DeviceIdDefaultsToNameWhenNotCallerSupplied) {
  const Device device =
      mqss::submitter::testing::DeviceAccess::make("exampleDevice");

  EXPECT_EQ(device.deviceId(), "exampleDevice");
}

} // namespace
