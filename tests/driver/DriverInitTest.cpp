/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "DriverTestSupport.h"

#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

const std::string Multicore = MQSS_TEST_MULTICORE_PATH;

TEST(DriverInit, LoadsAndInitializesAConfiguredDeviceLibrary) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  EXPECT_EQ(mc.events(), (std::vector<std::string>{"initialize"}));
  EXPECT_EQ(driver.shutdown(), QDMI_SUCCESS);
  EXPECT_EQ(mc.events(), (std::vector<std::string>{"initialize", "finalize"}));
}

TEST(DriverInit, RepeatedLineReusesTheLibraryRecord) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=a") +
                          configLine(Multicore, "MC", "TOKEN=b"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  EXPECT_EQ(mc.events(), (std::vector<std::string>{"initialize"}));
  const std::string open = loaderEntry("open", Multicore, "MC");
  const std::string close = loaderEntry("close", Multicore, "MC");
  EXPECT_EQ(countOf(hooks.loaderLog(), open), 2U);
  EXPECT_EQ(countOf(hooks.loaderLog(), close), 1U);

  ASSERT_EQ(driver.shutdown(), QDMI_SUCCESS);
  EXPECT_EQ(countOf(hooks.loaderLog(), close), 2U);
  EXPECT_EQ(mc.events(), (std::vector<std::string>{"initialize", "finalize"}));
}

TEST(DriverInit, SameLibraryUnderTwoPrefixesIsTwoRecords) {
  const MulticoreControl mc;
  // MC and the missing XX prefix name the same handle but are two records;
  // the XX record's symbol lookup fails and the whole init rolls back.
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Multicore, "XX"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  EXPECT_EQ(hooks.loaderLog(),
            (std::vector<std::string>{loaderEntry("open", Multicore, "MC"),
                                      loaderEntry("open", Multicore, "XX"),
                                      loaderEntry("close", Multicore, "XX"),
                                      loaderEntry("close", Multicore, "MC")}));
  EXPECT_EQ(mc.events(), (std::vector<std::string>{"initialize", "finalize"}));
}

TEST(DriverInit, ShutdownThenInitRereadsTheConfig) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  ASSERT_EQ(driver.shutdown(), QDMI_SUCCESS);

  config.write(configLine(Multicore, "MC", "UNKNOWN=1"));
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);

  config.write(configLine(Multicore, "MC"));
  EXPECT_EQ(driver.init(), QDMI_SUCCESS);
  EXPECT_EQ(driver.shutdown(), QDMI_SUCCESS);
  EXPECT_EQ(mc.events(), (std::vector<std::string>{"initialize", "finalize",
                                                   "initialize", "finalize"}));
}

TEST(DriverInit, MissingLibraryIsFatal) {
  const TempConfig config(configLine("/nonexistent/libnothing.so", "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  EXPECT_TRUE(hooks.loaderLog().empty());
}

TEST(DriverInit, MissingSymbolIsFatalAndClosesTheLibraryOnce) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "XX"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  EXPECT_EQ(hooks.loaderLog(),
            (std::vector<std::string>{loaderEntry("open", Multicore, "XX"),
                                      loaderEntry("close", Multicore, "XX")}));
  EXPECT_TRUE(mc.events().empty());
}

struct BadConfigCase {
  const char *name;
  std::string contents;
};

class DriverInitConfigErrors : public ::testing::TestWithParam<BadConfigCase> {
};

TEST_P(DriverInitConfigErrors, AreFatalAndOpenNoLibrary) {
  const TempConfig config(GetParam().contents);
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  EXPECT_TRUE(hooks.loaderLog().empty());
}

INSTANTIATE_TEST_SUITE_P(
    DriverInit, DriverInitConfigErrors,
    ::testing::Values(
        BadConfigCase{"MissingPrefix", Multicore + "\n"},
        BadConfigCase{"FieldWithoutEquals", configLine(Multicore, "MC", "x")},
        BadConfigCase{"UnknownKey", configLine(Multicore, "MC", "AUTHURL=x")},
        BadConfigCase{"DuplicateKey",
                      configLine(Multicore, "MC", "TOKEN=a TOKEN=b")},
        BadConfigCase{"EmptyValue", configLine(Multicore, "MC", "TOKEN=")},
        BadConfigCase{"NoDeviceLines", "# nothing here\n"},
        // A bad later line still opens nothing: the whole config is read and
        // validated first.
        BadConfigCase{"BadLaterLine",
                      configLine(Multicore, "MC") + "lonely-field\n"}),
    [](const ::testing::TestParamInfo<BadConfigCase> &info) {
      return std::string(info.param.name);
    });

TEST(DriverInit, EmptyQdmiConfIsFatal) {
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  const ScopedEnv empty("QDMI_CONF", "");
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  EXPECT_TRUE(hooks.loaderLog().empty());
}

TEST(DriverInit, MissingConfigFileIsFatal) {
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  const ScopedEnv missing("QDMI_CONF", "/nonexistent/mqss/qdmi.conf");
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
}

} // namespace
} // namespace mqss::qdmi_driver::testing
