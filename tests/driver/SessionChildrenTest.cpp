/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Child Devices in QDMI_session_init: one device session per QDMI_Child_Device,
// DEVICES order, malformed answers, warnings, and unwinding children before
// their parent.

#include "DriverTestSupport.h"

#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <qdmi/device.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

const std::string Multicore = MQSS_TEST_MULTICORE_PATH;

std::vector<int> sessionCores(const MulticoreControl &mc) {
  std::vector<int> cores;
  for (std::size_t id = 1; id <= mc.sessionCount(); ++id) {
    cores.push_back(mc.sessionCore(static_cast<int>(id)));
  }
  return cores;
}

TEST(SessionChildren, ChildrenFollowTheirParentInDevices) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 3U);
  EXPECT_EQ(sessionCores(mc), (std::vector<int>{-1, 0, 1}));
  EXPECT_EQ(eventsStartingWith(mc.events(), "session_"),
            (std::vector<std::string>{"session_alloc 1", "session_init 1",
                                      "session_alloc 2", "session_init 2",
                                      "session_alloc 3", "session_init 3"}));
}

TEST(SessionChildren, EachParentIsFollowedByItsOwnChildren) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 6U);
  EXPECT_EQ(sessionCores(mc), (std::vector<int>{-1, 0, 1, -1, 0, 1}));
}

TEST(SessionChildren, ChildSessionsGetTheParentsParameters) {
  const MulticoreControl mc;
  const TempConfig config(
      configLine(Multicore, "MC", "TOKEN=t BASEURL=u CUSTOM2=c"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  for (const int id : {2, 3}) {
    EXPECT_EQ(mc.sessionParameter(id, QDMI_DEVICE_SESSION_PARAMETER_TOKEN),
              "t");
    EXPECT_EQ(mc.sessionParameter(id, QDMI_DEVICE_SESSION_PARAMETER_BASEURL),
              "u");
    EXPECT_EQ(mc.sessionParameter(id, QDMI_DEVICE_SESSION_PARAMETER_CUSTOM2),
              "c");
  }
}

// The fixture matches a TOKEN injection against the session's core, which a
// session only has once CHILDDEVICE is set. The injection firing proves
// CHILDDEVICE came first.
TEST(SessionChildren, ChildDeviceIsSetBeforeTheOtherParameters) {
  const MulticoreControl mc;
  mc.inject(MC_OP_SESSION_SET_PARAMETER, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, 0,
            1, QDMI_ERROR_PERMISSIONDENIED);
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=t"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_ERROR_PERMISSIONDENIED);
}

class SessionChildrenNone : public ::testing::TestWithParam<int> {};

TEST_P(SessionChildrenNone, MeansTheParentAppearsAlone) {
  const MulticoreControl mc;
  mc.setChildDevicesMode(GetParam());
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 1U);
  EXPECT_EQ(mc.sessionCount(), 1U);
}

INSTANTIATE_TEST_SUITE_P(SessionChildren, SessionChildrenNone,
                         ::testing::Values(MC_CHILDREN_NOT_SUPPORTED,
                                           MC_CHILDREN_EMPTY));

struct MalformedCase {
  const char *name;
  int mode;
};

class SessionChildrenMalformed
    : public ::testing::TestWithParam<MalformedCase> {};

TEST_P(SessionChildrenMalformed, FailsSessionInitWithFatal) {
  const MulticoreControl mc;
  mc.setChildDevicesMode(GetParam().mode);
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_ERROR_FATAL);
  EXPECT_EQ(mc.sessionCount(), 1U); // no child session was opened
  EXPECT_EQ(mc.liveSessions(), 0U);
}

INSTANTIATE_TEST_SUITE_P(
    SessionChildren, SessionChildrenMalformed,
    ::testing::Values(MalformedCase{"BadSize", MC_CHILDREN_BAD_SIZE},
                      MalformedCase{"NullHandle", MC_CHILDREN_NULL_HANDLE},
                      MalformedCase{"RepeatedHandle",
                                    MC_CHILDREN_REPEATED_HANDLE},
                      MalformedCase{"SizeChanges", MC_CHILDREN_SIZE_CHANGES},
                      MalformedCase{"HugeSize", MC_CHILDREN_HUGE_SIZE}),
    [](const ::testing::TestParamInfo<MalformedCase> &info) {
      return std::string(info.param.name);
    });

class SessionChildrenQueryCall : public ::testing::TestWithParam<int> {};

TEST_P(SessionChildrenQueryCall, ErrorIsReturnedUnchanged) {
  const MulticoreControl mc;
  mc.inject(MC_OP_QUERY_DEVICE_PROPERTY, QDMI_DEVICE_PROPERTY_CHILDDEVICES,
            kMulticoreTargetParent, GetParam(), QDMI_ERROR_PERMISSIONDENIED);
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(mc.liveSessions(), 0U);
}

TEST_P(SessionChildrenQueryCall, WarningStillCreatesTheChildren) {
  const MulticoreControl mc;
  mc.inject(MC_OP_QUERY_DEVICE_PROPERTY, QDMI_DEVICE_PROPERTY_CHILDDEVICES,
            kMulticoreTargetParent, GetParam(), QDMI_WARN_GENERAL);
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 3U);
}

// 1: the size call; 2: the value call.
INSTANTIATE_TEST_SUITE_P(SessionChildren, SessionChildrenQueryCall,
                         ::testing::Values(1, 2));

struct ChildStepFailure {
  const char *name;
  int op;
  int detail;
};

class SessionChildrenUnwind
    : public ::testing::TestWithParam<ChildStepFailure> {};

TEST_P(SessionChildrenUnwind, FailureOnTheLaterChildFreesChildrenFirst) {
  const MulticoreControl mc;
  mc.inject(GetParam().op, GetParam().detail, 1, 1,
            QDMI_ERROR_PERMISSIONDENIED);
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=t"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_EQ(session.init(), QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(freedSessionIds(mc.events()), (std::vector<int>{3, 2, 1}));
  EXPECT_EQ(mc.liveSessions(), 0U);
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 3U);
}

INSTANTIATE_TEST_SUITE_P(
    SessionChildren, SessionChildrenUnwind,
    ::testing::Values(
        ChildStepFailure{"SetChildDevice", MC_OP_SESSION_SET_PARAMETER,
                         QDMI_DEVICE_SESSION_PARAMETER_CHILDDEVICE},
        ChildStepFailure{"SetToken", MC_OP_SESSION_SET_PARAMETER,
                         QDMI_DEVICE_SESSION_PARAMETER_TOKEN},
        ChildStepFailure{"SessionInit", MC_OP_SESSION_INIT,
                         kMulticoreAnyDetail}),
    [](const ::testing::TestParamInfo<ChildStepFailure> &info) {
      return std::string(info.param.name);
    });

// Children are one level deep. Any CHILDDEVICES query on a child's own device
// session would hit the injected failure and fail session_init.
TEST(SessionChildren, AChildrenOwnChildDevicesIsNeverQueried) {
  const MulticoreControl mc;
  for (const int core : {0, 1}) {
    mc.inject(MC_OP_QUERY_DEVICE_PROPERTY, QDMI_DEVICE_PROPERTY_CHILDDEVICES,
              core, 1, QDMI_ERROR_FATAL);
  }
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 3U);
}

TEST(SessionChildren, AllocationFailureWhileBuildingChildrenIsOutOfMemory) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  hooks.armCheckpoint("session_init.child_wrapper", 2);
  EXPECT_EQ(session.init(), QDMI_ERROR_OUTOFMEM);
  EXPECT_EQ(freedSessionIds(mc.events()), (std::vector<int>{2, 1}));
  EXPECT_EQ(mc.liveSessions(), 0U);
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  EXPECT_EQ(session.devices().size(), 3U);
}

TEST(SessionChildren, SessionFreeFreesChildrenBeforeTheirParent) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  session.free();
  EXPECT_EQ(freedSessionIds(mc.events()), (std::vector<int>{3, 2, 1}));
}

} // namespace
} // namespace mqss::qdmi_driver::testing
