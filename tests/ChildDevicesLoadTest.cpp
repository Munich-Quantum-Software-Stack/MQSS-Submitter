/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Load-time child discovery against the InstrumentedDriver's scenario control:
// what DriverImpl records and what Driver::devices() returns.

#include "fixtures/InstrumentedScenarioControl.h"

#include <algorithm>
#include <cstddef>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <internal/DriverImpl.h>
#include <limits>
#include <memory>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <string>
#include <vector>

namespace {

using mqss::submitter::Client;
using mqss::submitter::ErrorCode;
using mqss::submitter::internal::DriverImpl;
using mqss::submitter::testing::fixtures::InstrumentedScenario;
using mqss::submitter::testing::fixtures::kChildForeign;
using mqss::submitter::testing::fixtures::kChildNull;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::scenarioWithDevices;
using mqss::submitter::testing::fixtures::ScopedInstrumentedScenario;
using mqss::submitter::testing::fixtures::setChildren;

std::shared_ptr<DriverImpl> loadInstrumented() {
  auto driver = DriverImpl::load(kInstrumentedDriverPath);
  EXPECT_TRUE(driver.has_value());
  return driver ? *driver : nullptr;
}

std::vector<std::string> topLevelNames() {
  Client client;
  auto driver = client.loadDriver(kInstrumentedDriverPath, {});
  EXPECT_TRUE(driver.has_value());
  std::vector<std::string> names;
  for (const auto &device : driver->devices()) {
    names.emplace_back(device.name());
  }
  return names;
}

bool mentions(const DriverImpl &driver, std::size_t index,
              const std::string &text) {
  const auto &error = driver.devices().at(index).childrenError;
  return error.has_value() && error->code() == ErrorCode::NotSupported &&
         error->message().find(text) != std::string::npos;
}

TEST(ChildDevicesLoad, AcceptedListLinksRecordsAndHidesChildren) {
  auto scenario = scenarioWithDevices("1.3.1", {"mc", "core-0", "core-1"});
  setChildren(scenario, 0, {1, 2});
  const ScopedInstrumentedScenario installed{scenario};

  const auto driver = loadInstrumented();

  ASSERT_NE(driver, nullptr);
  EXPECT_EQ(driver->devices()[0].children, (std::vector<std::size_t>{1, 2}));
  EXPECT_EQ(driver->devices()[1].parent, 0U);
  EXPECT_EQ(driver->devices()[2].parent, 0U);
  EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"mc"}));
}

TEST(ChildDevicesLoad, NothingIsQueriedBeforeSpecVersion1_3_1) {
  auto scenario = scenarioWithDevices("1.3.0", {"mc", "core-0"});
  setChildren(scenario, 0, {1});
  const ScopedInstrumentedScenario installed{scenario};

  const auto driver = loadInstrumented();

  ASSERT_NE(driver, nullptr);
  EXPECT_EQ(installed.counters().childDevicesQueryCount, 0);
  EXPECT_TRUE(driver->devices()[0].children.empty());
  EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"mc", "core-0"}));
}

TEST(ChildDevicesLoad, ChildrenOutsideDevicesLoadButAreRejected) {
  auto scenario = scenarioWithDevices("1.3.3", {"mc"});
  setChildren(scenario, 0, {kChildForeign});
  const ScopedInstrumentedScenario installed{scenario};

  const auto driver = loadInstrumented();

  ASSERT_NE(driver, nullptr);
  EXPECT_TRUE(mentions(*driver, 0, "rule parts 1-2"));
  EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"mc"}));
}

TEST(ChildDevicesLoad, ZeroLengthListMeansNoChildren) {
  auto scenario = scenarioWithDevices("1.3.3", {"mc"});
  setChildren(scenario, 0, {});
  const ScopedInstrumentedScenario installed{scenario};

  const auto driver = loadInstrumented();

  ASSERT_NE(driver, nullptr);
  EXPECT_FALSE(driver->devices()[0].childrenError.has_value());
  EXPECT_TRUE(driver->devices()[0].children.empty());
}

TEST(ChildDevicesLoad, NullSelfAndRepeatedHandlesAreRejected) {
  for (const auto &entries : {std::vector<int>{1, kChildNull},
                              std::vector<int>{0}, std::vector<int>{1, 1}}) {
    auto scenario = scenarioWithDevices("1.3.3", {"mc", "core-0"});
    auto &list = scenario.children.at(0);
    list.firstCallStatus = 0;
    list.count = entries.size();
    std::copy(entries.begin(), entries.end(), list.entries.begin());
    const ScopedInstrumentedScenario installed{scenario};

    const auto driver = loadInstrumented();

    ASSERT_NE(driver, nullptr);
    EXPECT_TRUE(mentions(*driver, 0, "rule part 3"));
    EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"mc", "core-0"}));
  }
}

TEST(ChildDevicesLoad, AHandleListedTwiceInDevicesIsRejected) {
  auto scenario = scenarioWithDevices("1.3.3", {"mc", "core-0"});
  scenario.deviceCount = 3;
  scenario.devices = {0, 1, 1};
  setChildren(scenario, 0, {1});
  const ScopedInstrumentedScenario installed{scenario};

  const auto driver = loadInstrumented();

  ASSERT_NE(driver, nullptr);
  EXPECT_TRUE(mentions(*driver, 0, "rule part 3"));
}

TEST(ChildDevicesLoad, MalformedSizesLoadAndRejectTheListAsNotSupported) {
  struct Case {
    std::size_t reported;
    std::size_t second;
    bool secondUnset;
  };
  // A size that is not a multiple of the handle size, one that changes
  // between the calls, and one the value call does not report.
  for (const auto &sizes :
       {Case{sizeof(void *) + 1, 0, false},
        Case{2 * sizeof(void *), sizeof(void *), false}, Case{0, 0, true}}) {
    auto scenario = scenarioWithDevices("1.3.3", {"mc", "core-0", "core-1"});
    setChildren(scenario, 0, {1, 2});
    scenario.children.at(0).reportedBytesOverride = sizes.reported;
    scenario.children.at(0).secondCallBytesOverride = sizes.second;
    scenario.children.at(0).secondCallLeavesSizeUnset = sizes.secondUnset;
    const ScopedInstrumentedScenario installed{scenario};

    const auto driver = loadInstrumented();

    ASSERT_NE(driver, nullptr);
    EXPECT_TRUE(mentions(*driver, 0, "rule part 3"));
    EXPECT_EQ(topLevelNames(),
              (std::vector<std::string>{"mc", "core-0", "core-1"}));
  }
}

TEST(ChildDevicesLoad, OversizedListIsNotSupportedWithoutASecondQuery) {
  auto scenario = scenarioWithDevices("1.3.3", {"mc"});
  setChildren(scenario, 0, {kChildForeign});
  scenario.children.at(0).reportedBytesOverride =
      std::numeric_limits<std::size_t>::max() / sizeof(void *) * sizeof(void *);
  const ScopedInstrumentedScenario installed{scenario};

  const auto driver = loadInstrumented();

  ASSERT_NE(driver, nullptr);
  EXPECT_TRUE(mentions(*driver, 0, "rule part 3"));
  EXPECT_EQ(installed.counters().childDevicesQueryCount, 1);
}

TEST(ChildDevicesLoad, AFailingQueryIsStoredWithItsMappedCode) {
  struct Case {
    int first;
    int second;
    ErrorCode code;
  };
  for (const auto &testCase : {Case{-8, 0, ErrorCode::PermissionDenied},
                               Case{0, -1, ErrorCode::Fatal}}) {
    auto scenario = scenarioWithDevices("1.3.3", {"mc", "core-0"});
    setChildren(scenario, 0, {1});
    scenario.children.at(0).firstCallStatus = testCase.first;
    scenario.children.at(0).secondCallStatus = testCase.second;
    const ScopedInstrumentedScenario installed{scenario};

    const auto driver = loadInstrumented();

    ASSERT_NE(driver, nullptr);
    const auto &error = driver->devices()[0].childrenError;
    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->code(), testCase.code);
  }
}

TEST(ChildDevicesLoad, WarningStatusesStillAcceptTheList) {
  auto scenario = scenarioWithDevices("1.3.3", {"mc", "core-0"});
  setChildren(scenario, 0, {1});
  scenario.children.at(0).firstCallStatus = 1;
  scenario.children.at(0).secondCallStatus = 1;
  const ScopedInstrumentedScenario installed{scenario};

  const auto driver = loadInstrumented();

  ASSERT_NE(driver, nullptr);
  EXPECT_EQ(driver->devices()[0].children, (std::vector<std::size_t>{1}));
}

TEST(ChildDevicesLoad, ClaimedTwiceCycleAndGrandchildFollowRulePart4) {
  {
    // A->[x], B->[x]: both rejected.
    auto scenario = scenarioWithDevices("1.3.3", {"A", "B", "x"});
    setChildren(scenario, 0, {2});
    setChildren(scenario, 1, {2});
    const ScopedInstrumentedScenario installed{scenario};
    const auto driver = loadInstrumented();
    ASSERT_NE(driver, nullptr);
    EXPECT_TRUE(mentions(*driver, 0, "rule part 4"));
    EXPECT_TRUE(mentions(*driver, 1, "rule part 4"));
    EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"A", "B", "x"}));
  }
  {
    // A->[B], B->[A]: both rejected.
    auto scenario = scenarioWithDevices("1.3.3", {"A", "B"});
    setChildren(scenario, 0, {1});
    setChildren(scenario, 1, {0});
    const ScopedInstrumentedScenario installed{scenario};
    const auto driver = loadInstrumented();
    ASSERT_NE(driver, nullptr);
    EXPECT_TRUE(mentions(*driver, 0, "rule part 4"));
    EXPECT_TRUE(mentions(*driver, 1, "rule part 4"));
    EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"A", "B"}));
  }
  {
    // A->[B], B->[C]: A rejected, C is B's child.
    auto scenario = scenarioWithDevices("1.3.3", {"A", "B", "C"});
    setChildren(scenario, 0, {1});
    setChildren(scenario, 1, {2});
    const ScopedInstrumentedScenario installed{scenario};
    const auto driver = loadInstrumented();
    ASSERT_NE(driver, nullptr);
    EXPECT_TRUE(mentions(*driver, 0, "rule part 4"));
    EXPECT_EQ(driver->devices()[2].parent, 1U);
    EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"A", "B"}));
  }
}

TEST(ChildDevicesLoad, AChildNamedByARejectedAndAnAcceptedListIsAccepted) {
  // A->[x, foreign], B->[x]
  auto scenario = scenarioWithDevices("1.3.3", {"A", "B", "x"});
  setChildren(scenario, 0, {2, kChildForeign});
  setChildren(scenario, 1, {2});
  const ScopedInstrumentedScenario installed{scenario};

  const auto driver = loadInstrumented();

  ASSERT_NE(driver, nullptr);
  EXPECT_TRUE(mentions(*driver, 0, "rule parts 1-2"));
  EXPECT_EQ(driver->devices()[2].parent, 1U);
  EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"A", "B"}));
}

TEST(ChildDevicesLoad, InvalidParentsKeepTheirListedHandlesTopLevelInOrder) {
  // DEVICES = [A, a1, B, b1, C, c1]; B's list names a foreign handle.
  auto scenario =
      scenarioWithDevices("1.3.3", {"A", "a1", "B", "b1", "C", "c1"});
  setChildren(scenario, 0, {1});
  setChildren(scenario, 2, {3, kChildForeign});
  setChildren(scenario, 4, {5});
  const ScopedInstrumentedScenario installed{scenario};

  EXPECT_EQ(topLevelNames(), (std::vector<std::string>{"A", "B", "b1", "C"}));
}

} // namespace
