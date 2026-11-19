/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// driver_init's return codes, rollback, the failed-finalize mark, and the
// stderr line.

#include "DriverTestSupport.h"

#include <algorithm>
#include <dlfcn.h>
#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

const std::string Multicore = MQSS_TEST_MULTICORE_PATH;
const std::string OtherMulticore = MQSS_TEST_MULTICORE_OTHER_VERSION_PATH;
const std::string Example = MQSS_TEST_EXAMPLE_DEVICE_PATH;

// Whether `path` is mapped in this process right now, without loading it.
bool isLoaded(const std::string &path) {
  void *handle = dlopen(path.c_str(), RTLD_NOW | RTLD_NOLOAD);
  if (handle == nullptr) {
    return false;
  }
  dlclose(handle);
  return true;
}

TEST(DriverInitCodes, SecondInitReturnsBadStateAndChangesNothing) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const auto log = hooks.loaderLog();
  const auto events = mc.events();
  EXPECT_EQ(driver.init(), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(hooks.loaderLog(), log);
  EXPECT_EQ(mc.events(), events);
}

TEST(DriverInitCodes, ArmedCheckpointReturnsOutOfMemoryAndRollsBack) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Example, "CXX"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  hooks.armCheckpoint("driver_init.library_record", 2);
  EXPECT_EQ(driver.init(), QDMI_ERROR_OUTOFMEM);
  EXPECT_EQ(hooks.loaderLog(),
            (std::vector<std::string>{loaderEntry("open", Multicore, "MC"),
                                      loaderEntry("close", Multicore, "MC")}));
  EXPECT_EQ(mc.events(), (std::vector<std::string>{"initialize", "finalize"}));
  // The failure left nothing behind: a clean retry succeeds.
  EXPECT_EQ(driver.init(), QDMI_SUCCESS);
}

TEST(DriverInitCodes, WarningFromInitializeStillSucceeds) {
  const MulticoreControl mc;
  mc.inject(MC_OP_INITIALIZE, kMulticoreAnyDetail, kMulticoreTargetAny, 1,
            QDMI_WARN_GENERAL);
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  EXPECT_EQ(driver.init(), QDMI_SUCCESS);
}

TEST(DriverInitRollback, FinalizesInitializedLibrariesInReverseAndClosesOnce) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Example, "CXX") +
                          configLine("/nonexistent/libnothing.so", "NO"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  EXPECT_EQ(hooks.loaderLog(),
            (std::vector<std::string>{loaderEntry("open", Multicore, "MC"),
                                      loaderEntry("open", Example, "CXX"),
                                      loaderEntry("close", Example, "CXX"),
                                      loaderEntry("close", Multicore, "MC")}));
  EXPECT_EQ(mc.events(), (std::vector<std::string>{"initialize", "finalize"}));
}

// A handle whose open cannot be logged is closed at once, so rollback, which
// only knows logged records, leaks nothing.
TEST(DriverInitRollback, OpenThatCannotBeLoggedIsClosedAtOnce) {
  if (isLoaded(OtherMulticore)) {
    GTEST_SKIP() << OtherMulticore << " is already loaded in this process";
  }
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(OtherMulticore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  hooks.armCheckpoint("loader.after_open", 2);
  EXPECT_EQ(driver.init(), QDMI_ERROR_OUTOFMEM);
  EXPECT_EQ(hooks.loaderLog(),
            (std::vector<std::string>{loaderEntry("open", Multicore, "MC"),
                                      loaderEntry("close", Multicore, "MC")}));
  // Nothing else holds the second library, so the dropped reference unloaded
  // it.
  EXPECT_FALSE(isLoaded(OtherMulticore));
  EXPECT_EQ(driver.init(), QDMI_SUCCESS);
}

TEST(DriverInitRollback, FailingInitializeIsFatalAndNotFinalized) {
  const MulticoreControl mc;
  mc.inject(MC_OP_INITIALIZE, kMulticoreAnyDetail, kMulticoreTargetAny, 1,
            QDMI_ERROR_FATAL);
  const TempConfig config(configLine(Example, "CXX") +
                          configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  EXPECT_EQ(hooks.loaderLog(),
            (std::vector<std::string>{loaderEntry("open", Example, "CXX"),
                                      loaderEntry("open", Multicore, "MC"),
                                      loaderEntry("close", Multicore, "MC"),
                                      loaderEntry("close", Example, "CXX")}));
  EXPECT_TRUE(mc.events().empty()); // never initialized, never finalized
}

TEST(DriverUnusable, FailedFinalizeInShutdownIsFatalAndPermanent) {
  const MulticoreControl mc;
  mc.inject(MC_OP_FINALIZE, kMulticoreAnyDetail, kMulticoreTargetAny, 1,
            QDMI_ERROR_FATAL);
  const TempConfig config(configLine(Multicore, "MC"));
  {
    DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
    const DriverHooks hooks(driver.module());
    ASSERT_EQ(driver.init(), QDMI_SUCCESS);
    EXPECT_EQ(driver.shutdown(), QDMI_ERROR_FATAL);
    EXPECT_EQ(countOf(hooks.loaderLog(), loaderEntry("close", Multicore, "MC")),
              0U);
    EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  }
  // The caller's dlclose does not clear the mark: the Driver pinned itself.
  DriverUnderTest reloaded(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  EXPECT_EQ(reloaded.init(), QDMI_ERROR_FATAL);

  // Only the test hook clears it.
  const DriverHooks hooks(reloaded.module());
  EXPECT_EQ(reloaded.init(), QDMI_SUCCESS);
}

TEST(DriverUnusable, FailedFinalizeDuringRollbackKeepsOutOfMemory) {
  const MulticoreControl mc;
  mc.inject(MC_OP_FINALIZE, kMulticoreAnyDetail, kMulticoreTargetAny, 1,
            QDMI_ERROR_FATAL);
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Example, "CXX"));
  {
    DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
    const DriverHooks hooks(driver.module());
    hooks.armCheckpoint("driver_init.library_record", 2);
    EXPECT_EQ(driver.init(), QDMI_ERROR_OUTOFMEM);
    EXPECT_EQ(countOf(hooks.loaderLog(), loaderEntry("close", Multicore, "MC")),
              0U);
    EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  }
  // A rollback's failed finalize survives the caller's dlclose, too.
  DriverUnderTest reloaded(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  EXPECT_EQ(reloaded.init(), QDMI_ERROR_FATAL);
  const DriverHooks hooks(reloaded.module()); // clears the mark for later tests
}

// The reference that keeps the Driver loaded is a checked prerequisite, taken
// before any device library is opened.
TEST(DriverUnusable, OwnModuleReferenceFailureOpensNoLibrary) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  hooks.armCheckpoint("driver_init.own_module", 1);
  ::testing::internal::CaptureStderr();
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  const std::string output = ::testing::internal::GetCapturedStderr();
  EXPECT_EQ(std::count(output.begin(), output.end(), '\n'), 1) << output;
  EXPECT_TRUE(hooks.loaderLog().empty());
  EXPECT_TRUE(mc.events().empty());
  EXPECT_EQ(driver.init(), QDMI_SUCCESS); // nothing was marked
}

// The other half of the invariant: a clean shutdown drops the own-module
// reference, so the Driver can unload. It also shows that the reload tests
// above are not passing only because the Driver can never unload.
TEST(DriverUnusable, CleanShutdownLetsTheDriverUnload) {
  if (isLoaded(MQSS_TEST_DRIVER_PATH)) {
    GTEST_SKIP() << "the Driver is already loaded in this process";
  }
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  {
    DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
    ASSERT_EQ(driver.init(), QDMI_SUCCESS);
    ASSERT_EQ(driver.shutdown(), QDMI_SUCCESS);
  }
  EXPECT_FALSE(isLoaded(MQSS_TEST_DRIVER_PATH));
}

TEST(DriverUnusable, FailedFinalizeDuringRollbackKeepsFatal) {
  const MulticoreControl mc;
  mc.inject(MC_OP_FINALIZE, kMulticoreAnyDetail, kMulticoreTargetAny, 1,
            QDMI_ERROR_FATAL);
  const MulticoreControl other(OtherMulticore.c_str());
  other.inject(MC_OP_INITIALIZE, kMulticoreAnyDetail, kMulticoreTargetAny, 1,
               QDMI_ERROR_FATAL);
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(OtherMulticore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  EXPECT_EQ(countOf(hooks.loaderLog(), loaderEntry("close", Multicore, "MC")),
            0U);
  EXPECT_EQ(
      countOf(hooks.loaderLog(), loaderEntry("close", OtherMulticore, "MC")),
      1U);
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
}

TEST(DriverDiagnostics, LibraryErrorNamesFileLineLibraryButNeverAToken) {
  const TempConfig config(
      "# a comment\n" +
      configLine("/nonexistent/libnothing.so", "NO", "TOKEN=s3cr3t-token"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ::testing::internal::CaptureStderr();
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  const std::string output = ::testing::internal::GetCapturedStderr();
  EXPECT_NE(output.find(config.path() + ":2"), std::string::npos) << output;
  EXPECT_NE(output.find("/nonexistent/libnothing.so"), std::string::npos);
  EXPECT_NE(output.find("NO"), std::string::npos);
  EXPECT_EQ(output.find("s3cr3t-token"), std::string::npos) << output;
  EXPECT_EQ(std::count(output.begin(), output.end(), '\n'), 1);
}

// An allocation failure keeps the location it happened at.
TEST(DriverDiagnostics, AllocationFailureOnALaterLineNamesThatLine) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC") +
                          configLine(Example, "CXX", "TOKEN=s3cr3t-token"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_HOOKS_PATH, config);
  const DriverHooks hooks(driver.module());
  hooks.armCheckpoint("driver_init.library_record", 2);
  ::testing::internal::CaptureStderr();
  EXPECT_EQ(driver.init(), QDMI_ERROR_OUTOFMEM);
  const std::string output = ::testing::internal::GetCapturedStderr();
  EXPECT_NE(output.find(config.path() + ":2"), std::string::npos) << output;
  EXPECT_NE(output.find(Example), std::string::npos) << output;
  EXPECT_NE(output.find("prefix CXX"), std::string::npos) << output;
  EXPECT_NE(output.find("out of memory"), std::string::npos) << output;
  EXPECT_EQ(output.find("s3cr3t-token"), std::string::npos) << output;
  EXPECT_EQ(std::count(output.begin(), output.end(), '\n'), 1) << output;
}

TEST(DriverDiagnostics, ConfigErrorNamesFileLineButNeverAToken) {
  const TempConfig config(
      configLine(Multicore, "MC", "TOKEN=s3cr3t-token TOKEN=s3cr3t-token"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ::testing::internal::CaptureStderr();
  EXPECT_EQ(driver.init(), QDMI_ERROR_FATAL);
  const std::string output = ::testing::internal::GetCapturedStderr();
  EXPECT_NE(output.find(config.path() + ":1"), std::string::npos) << output;
  EXPECT_EQ(output.find("s3cr3t-token"), std::string::npos) << output;
}

TEST(DriverDiagnostics, SuccessWritesNothing) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC", "TOKEN=s3cr3t-token"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ::testing::internal::CaptureStderr();
  EXPECT_EQ(driver.init(), QDMI_SUCCESS);
  EXPECT_EQ(driver.shutdown(), QDMI_SUCCESS);
  EXPECT_EQ(::testing::internal::GetCapturedStderr(), "");
}

} // namespace
} // namespace mqss::qdmi_driver::testing
