/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// QDMI_session_init over the configured devices: parameter forwarding and
// TOKEN precedence, the LIBRARYVERSION check, warnings, and unwinding. The
// fixture reports no Child Devices here, so only configured devices exist;
// SessionChildrenTest covers children.

#include "DriverTestSupport.h"

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <qdmi/client.h>
#include <qdmi/device.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

const std::string Multicore = MQSS_TEST_MULTICORE_PATH;
const std::string OtherMulticore = MQSS_TEST_MULTICORE_OTHER_VERSION_PATH;
const std::string SpecVersion = MQSS_TEST_SPEC_VERSION;

class SessionInitTest : public ::testing::Test {
protected:
  SessionInitTest() { mc_.setChildDevicesMode(MC_CHILDREN_NOT_SUPPORTED); }

  [[nodiscard]] std::optional<std::string> parameter(int session,
                                                     int param) const {
    return mc_.sessionParameter(session, param);
  }

  const MulticoreControl mc_;
};

TEST_F(SessionInitTest, OpensOneDeviceSessionPerConfigLineInOrder) {
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=a") +
                          configLine(Multicore, "MC", "TOKEN=b"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 2U);
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_TOKEN), "a");
  EXPECT_EQ(parameter(2, QDMI_DEVICE_SESSION_PARAMETER_TOKEN), "b");
  EXPECT_EQ(eventsStartingWith(mc_.events(), "session_"),
            (std::vector<std::string>{"session_alloc 1", "session_init 1",
                                      "session_alloc 2", "session_init 2"}));
}

TEST_F(SessionInitTest, NonEmptyClientTokenWins) {
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=config"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.setToken("client"), QDMI_SUCCESS);
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_TOKEN), "client");
}

TEST_F(SessionInitTest, EmptyClientTokenFallsBackToTheConfigToken) {
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=config"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.setToken(""), QDMI_SUCCESS);
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_TOKEN), "config");
}

TEST_F(SessionInitTest, UnsetClientTokenFallsBackToTheConfigToken) {
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=config"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_TOKEN), "config");
}

TEST_F(SessionInitTest, NoTokenAnywhereSendsNone) {
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.setToken(""), QDMI_SUCCESS);
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_TOKEN), std::nullopt);
}

TEST_F(SessionInitTest, ClientTokenIsSentWithoutAConfigToken) {
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.setToken("client"), QDMI_SUCCESS);
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_TOKEN), "client");
}

TEST_F(SessionInitTest, NullProbeStoresNothingAndALaterTokenReplaces) {
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.setToken("first"), QDMI_SUCCESS);
  ASSERT_EQ(session.setToken("second"), QDMI_SUCCESS);
  ASSERT_EQ(driver.api().sessionSetParameter(
                session.get(), QDMI_SESSION_PARAMETER_TOKEN, 0, nullptr),
            QDMI_SUCCESS);
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_TOKEN), "second");
}

TEST_F(SessionInitTest, BaseUrlAndCustomParametersArriveAsStrings) {
  const TempConfig config(configLine(
      Multicore, "MC",
      "BASEURL=https://qpu.example/api?x=1 CUSTOM1=one CUSTOM5=five=5"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_BASEURL),
            "https://qpu.example/api?x=1");
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_CUSTOM1), "one");
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_CUSTOM5), "five=5");
  EXPECT_EQ(parameter(1, QDMI_DEVICE_SESSION_PARAMETER_CUSTOM2), std::nullopt);
}

TEST_F(SessionInitTest, StateRules) {
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  EXPECT_EQ(driver.api().sessionInit(nullptr), QDMI_ERROR_INVALIDARGUMENT);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.init(), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(session.setToken("late"), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(driver.api().sessionSetParameter(
                session.get(), QDMI_SESSION_PARAMETER_TOKEN, 0, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(mc_.sessionCount(), 1U); // the second init created nothing
}

TEST_F(SessionInitTest, DevicesFollowsQdmiQueryRules) {
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  std::size_t bytes = 0;
  ASSERT_EQ(
      driver.api().sessionQuerySessionProperty(
          session.get(), QDMI_SESSION_PROPERTY_DEVICES, 0, nullptr, &bytes),
      QDMI_SUCCESS);
  EXPECT_EQ(bytes, 2 * sizeof(QDMI_Device));
  std::array<QDMI_Device, 1> tooSmall{};
  EXPECT_EQ(driver.api().sessionQuerySessionProperty(
                session.get(), QDMI_SESSION_PROPERTY_DEVICES, sizeof(tooSmall),
                tooSmall.data(), nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  const auto first = session.devices();
  EXPECT_EQ(session.devices(), first); // same handles on every call
  EXPECT_NE(first[0], first[1]);
  EXPECT_EQ(
      driver.api().sessionQuerySessionProperty(
          session.get(), QDMI_SESSION_PROPERTY_CUSTOM1, 0, nullptr, &bytes),
      QDMI_ERROR_NOTSUPPORTED);
}

TEST_F(SessionInitTest, WarningsFromDeviceStepsStillSucceed) {
  mc_.inject(MC_OP_SESSION_ALLOC, kMulticoreAnyDetail, kMulticoreTargetAny, 1,
             QDMI_WARN_GENERAL);
  mc_.inject(MC_OP_SESSION_SET_PARAMETER, QDMI_DEVICE_SESSION_PARAMETER_TOKEN,
             kMulticoreTargetParent, 1, QDMI_WARN_GENERAL);
  mc_.inject(MC_OP_SESSION_INIT, kMulticoreAnyDetail, kMulticoreTargetParent, 1,
             QDMI_WARN_GENERAL);
  mc_.inject(MC_OP_QUERY_DEVICE_PROPERTY, QDMI_DEVICE_PROPERTY_LIBRARYVERSION,
             kMulticoreTargetParent, 2, QDMI_WARN_GENERAL);
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=t"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 1U);
}

TEST_F(SessionInitTest, ShutdownFreesOpenSessionsBeforeFinalize) {
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  ASSERT_EQ(driver.shutdown(), QDMI_SUCCESS);
  EXPECT_EQ(mc_.liveSessions(), 0U);
  const auto events = mc_.events();
  ASSERT_GE(events.size(), 3U);
  EXPECT_EQ(std::vector<std::string>(events.end() - 3, events.end()),
            (std::vector<std::string>{"session_free 2", "session_free 1",
                                      "finalize"}));
}

TEST_F(SessionInitTest, SessionFreeFreesDeviceSessionsInReverse) {
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  session.free();
  EXPECT_EQ(freedSessionIds(mc_.events()), (std::vector<int>{2, 1}));
  EXPECT_EQ(mc_.liveSessions(), 0U);
}

// An injected failure on the second configured device: session_init returns
// the device's own code, frees what it created newest first, and can be
// retried once the failure is gone (injections fire once).
struct StepFailure {
  const char *name;
  int op;
  int detail;
  int target;
  int nth;
};

class SessionInitUnwind : public SessionInitTest,
                          public ::testing::WithParamInterface<StepFailure> {};

TEST_P(SessionInitUnwind, ReturnsTheDeviceCodeFreesInReverseAndRetries) {
  const StepFailure &step = GetParam();
  mc_.inject(step.op, step.detail, step.target, step.nth,
             QDMI_ERROR_PERMISSIONDENIED);
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=a") +
                          configLine(Multicore, "MC", "TOKEN=b"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(mc_.liveSessions(), 0U);
  const auto freed = freedSessionIds(mc_.events());
  EXPECT_TRUE(std::is_sorted(freed.rbegin(), freed.rend()));
  EXPECT_EQ(freed.size(), mc_.sessionCount());

  // Back to allocated: DEVICES is BADSTATE, and a retry succeeds.
  std::size_t bytes = 0;
  EXPECT_EQ(
      driver.api().sessionQuerySessionProperty(
          session.get(), QDMI_SESSION_PROPERTY_DEVICES, 0, nullptr, &bytes),
      QDMI_ERROR_BADSTATE);
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 2U);
}

INSTANTIATE_TEST_SUITE_P(
    SessionInit, SessionInitUnwind,
    ::testing::Values(
        StepFailure{"SessionAlloc", MC_OP_SESSION_ALLOC, kMulticoreAnyDetail,
                    kMulticoreTargetAny, 2},
        StepFailure{"SetToken", MC_OP_SESSION_SET_PARAMETER,
                    QDMI_DEVICE_SESSION_PARAMETER_TOKEN, kMulticoreTargetParent,
                    2},
        StepFailure{"SessionInit", MC_OP_SESSION_INIT, kMulticoreAnyDetail,
                    kMulticoreTargetParent, 2},
        StepFailure{"LibraryVersionSize", MC_OP_QUERY_DEVICE_PROPERTY,
                    QDMI_DEVICE_PROPERTY_LIBRARYVERSION, kMulticoreTargetParent,
                    3},
        StepFailure{"LibraryVersionValue", MC_OP_QUERY_DEVICE_PROPERTY,
                    QDMI_DEVICE_PROPERTY_LIBRARYVERSION, kMulticoreTargetParent,
                    4}),
    [](const ::testing::TestParamInfo<StepFailure> &info) {
      return std::string(info.param.name);
    });

// LIBRARYVERSION must parse strictly to exactly this binary's Spec Version.
struct VersionCase {
  const char *name;
  std::string bytes;
  int expected;
};

std::string otherSpecVersion() {
  return SpecVersion == "1.3.3" ? "1.3.2" : "1.3.3";
}

std::vector<VersionCase> versionCases() {
  using namespace std::string_literals;
  return {
      {"Exact", SpecVersion + "\0"s, QDMI_SUCCESS},
      {"PaddedAfterTheNul", SpecVersion + "\0\0\0"s, QDMI_SUCCESS},
      {"OtherVersion", otherSpecVersion() + "\0"s, QDMI_ERROR_NOTSUPPORTED},
      {"TwoComponents", "1.3\0"s, QDMI_ERROR_NOTSUPPORTED},
      {"FourComponents", SpecVersion + ".0\0"s, QDMI_ERROR_NOTSUPPORTED},
      {"LeadingZero", "0" + SpecVersion + "\0"s, QDMI_ERROR_NOTSUPPORTED},
      {"Overflow", "4294967297" + SpecVersion.substr(1) + "\0"s,
       QDMI_ERROR_NOTSUPPORTED},
      {"NoNul", SpecVersion, QDMI_ERROR_NOTSUPPORTED},
      {"Empty", "\0"s, QDMI_ERROR_NOTSUPPORTED},
      {"TooLong", SpecVersion + std::string(80, '\0'), QDMI_ERROR_NOTSUPPORTED},
  };
}

class SessionInitVersion : public SessionInitTest,
                           public ::testing::WithParamInterface<VersionCase> {};

TEST_P(SessionInitVersion, AcceptsOnlyThisBinarysSpecVersion) {
  mc_.setLibraryVersion(GetParam().bytes);
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), GetParam().expected);
  if (GetParam().expected != QDMI_SUCCESS) {
    EXPECT_EQ(mc_.liveSessions(), 0U);
  }
}

INSTANTIATE_TEST_SUITE_P(SessionInit, SessionInitVersion,
                         ::testing::ValuesIn(versionCases()),
                         [](const ::testing::TestParamInfo<VersionCase> &info) {
                           return std::string(info.param.name);
                         });

TEST_F(SessionInitTest, DeviceBuiltForTheOtherSpecVersionIsNotSupported) {
  const MulticoreControl other(OtherMulticore.c_str());
  other.setChildDevicesMode(MC_CHILDREN_NOT_SUPPORTED);
  const TempConfig config(configLine(OtherMulticore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(other.liveSessions(), 0U);
}

TEST_F(SessionInitTest, MixedSpecVersionConfigIsNotSupported) {
  const MulticoreControl other(OtherMulticore.c_str());
  other.setChildDevicesMode(MC_CHILDREN_NOT_SUPPORTED);
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(OtherMulticore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(mc_.liveSessions(), 0U);
  EXPECT_EQ(other.liveSessions(), 0U);
}

} // namespace
} // namespace mqss::qdmi_driver::testing
