/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// End to end: the library over the real mqss-qdmi-driver v1.3.3 binary, which
// loads the real multicore test device library -- Parent Device "mc" with Child
// Devices "mc-core-0" and "mc-core-1". Built only when
// MQSS_SUBMITTER_BUILD_DRIVER is on.

#include "fixtures/MulticoreEndToEnd.h"

#include <chrono>
#include <cstdint>
#include <expected>
#include <gtest/gtest.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Driver.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace std::chrono_literals;
using mqss::submitter::Client;
using mqss::submitter::Device;
using mqss::submitter::Driver;
using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::Job;
using mqss::submitter::JobStatus;
using mqss::submitter::SessionConfig;
using mqss::submitter::testing::fixtures::MulticoreFixture;
using mqss::submitter::testing::fixtures::qasm2Request;
using mqss::submitter::testing::fixtures::ScopedDriverConfig;

std::vector<std::string> namesOf(const std::vector<Device> &devices) {
  std::vector<std::string> names;
  names.reserve(devices.size());
  for (const Device &device : devices) {
    names.emplace_back(device.name());
  }
  return names;
}

// Waits for `job` and checks the multicore device's results for it: every
// shot measures "0".
void expectDone(Job &job, std::uint64_t shots) {
  const auto status = job.wait(5s);
  ASSERT_TRUE(status.has_value()) << status.error().message();
  EXPECT_EQ(*status, JobStatus::Done);
  const auto counts = job.counts();
  ASSERT_TRUE(counts.has_value()) << counts.error().message();
  EXPECT_EQ(counts->size(), 1U);
  EXPECT_EQ(counts->at("0"), shots);
}

class ChildDevicesEndToEnd : public testing::Test {
protected:
  ChildDevicesEndToEnd()
      : fixture_(MQSS_TEST_E2E_MULTICORE_PATH),
        config_(MQSS_TEST_E2E_MULTICORE_PATH) {}

  std::expected<Driver, Error> load() {
    return client_.loadDriver(MQSS_TEST_E2E_DRIVER_PATH, SessionConfig{});
  }

  MulticoreFixture fixture_;
  ScopedDriverConfig config_;
  Client client_;
};

TEST_F(ChildDevicesEndToEnd, DevicesAreTopLevelAndChildrenAreInOrder) {
  ASSERT_TRUE(fixture_.loaded());
  auto driver = load();
  ASSERT_TRUE(driver.has_value()) << driver.error().message();
  const auto devices = driver->devices();
  ASSERT_EQ(namesOf(devices), (std::vector<std::string>{"mc"}));
  const auto children = devices.front().children();
  ASSERT_TRUE(children.has_value()) << children.error().message();
  EXPECT_EQ(namesOf(*children),
            (std::vector<std::string>{"mc-core-0", "mc-core-1"}));
}

TEST_F(ChildDevicesEndToEnd, OpensAChildDeviceByName) {
  auto device =
      client_.openDevice(MQSS_TEST_E2E_DRIVER_PATH, "mc-core-1", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  EXPECT_EQ(device->name(), "mc-core-1");
  EXPECT_EQ(device->deviceId(), "mc-core-1");
}

TEST_F(ChildDevicesEndToEnd, DirectJobOnAChildDeviceRuns) {
  auto device =
      client_.openDevice(MQSS_TEST_E2E_DRIVER_PATH, "mc-core-0", {}, {});
  ASSERT_TRUE(device.has_value()) << device.error().message();
  auto job = device->createJob(qasm2Request(4));
  ASSERT_TRUE(job.has_value()) << job.error().message();
  ASSERT_TRUE(job->submit().has_value());
  expectDone(*job, 4);
}

TEST_F(ChildDevicesEndToEnd, BatchOfChildJobsRunsAndEachResultIsReadable) {
  auto driver = load();
  ASSERT_TRUE(driver.has_value()) << driver.error().message();
  const auto devices = driver->devices();
  const Device &mc = devices.front();
  const auto children = mc.children();
  ASSERT_TRUE(children.has_value()) << children.error().message();
  std::vector<Job> jobs;
  for (const Device &child : *children) {
    auto job = child.createJob(qasm2Request(3));
    ASSERT_TRUE(job.has_value()) << job.error().message();
    jobs.push_back(std::move(*job));
  }
  auto batch = mc.createBatchJob(jobs);
  ASSERT_TRUE(batch.has_value()) << batch.error().message();
  const auto submitted = batch->submit();
  ASSERT_TRUE(submitted.has_value()) << submitted.error().message();
  for (Job &job : jobs) {
    expectDone(job, 3);
  }
}

TEST_F(ChildDevicesEndToEnd, ChildDeviceAndItsJobsOutliveTheParentHandle) {
  std::optional<Device> child;
  {
    auto driver = load();
    ASSERT_TRUE(driver.has_value()) << driver.error().message();
    auto devices = driver->devices();
    auto children = devices.front().children();
    ASSERT_TRUE(children.has_value()) << children.error().message();
    child.emplace(std::move(children->at(1)));
  } // the Driver and Parent Device handles are gone
  auto job = child->createJob(qasm2Request(2));
  ASSERT_TRUE(job.has_value()) << job.error().message();
  ASSERT_TRUE(job->submit().has_value());
  child.reset(); // the Job alone keeps the Driver loaded
  expectDone(*job, 2);
}

TEST_F(ChildDevicesEndToEnd, EmptyBatchAndEmptyPayloadAreTheDevicesError) {
  auto driver = load();
  ASSERT_TRUE(driver.has_value()) << driver.error().message();
  const auto devices = driver->devices();
  const Device &mc = devices.front();
  const auto batch = mc.createBatchJob({});
  ASSERT_FALSE(batch.has_value());
  EXPECT_EQ(batch.error().code(), ErrorCode::InvalidArgument);
  auto job = mc.createJob();
  ASSERT_TRUE(job.has_value()) << job.error().message();
  const auto set =
      job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2, {});
  ASSERT_FALSE(set.has_value());
  EXPECT_EQ(set.error().code(), ErrorCode::InvalidArgument);
}

TEST(ChildDevicesEndToEndVersion, WrongSpecVersionDeviceIsNotSupported) {
  const MulticoreFixture fixture(MQSS_TEST_E2E_MULTICORE_V1_3_2_PATH);
  const ScopedDriverConfig config(MQSS_TEST_E2E_MULTICORE_V1_3_2_PATH);
  Client client;
  const auto driver =
      client.loadDriver(MQSS_TEST_E2E_DRIVER_PATH, SessionConfig{});
  ASSERT_FALSE(driver.has_value());
  EXPECT_EQ(driver.error().code(), ErrorCode::NotSupported)
      << driver.error().message();
}

} // namespace
