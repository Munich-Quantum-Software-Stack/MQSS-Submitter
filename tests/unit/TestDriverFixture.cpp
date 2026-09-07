/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file TestDriverFixture.cpp
/// @brief Proves one version's driver/device pair is a runnable QDMI setup.
///
/// Parameterised by environment rather than by a gtest value parameter: each
/// version runs in its own process, because all seven driver libraries would
/// otherwise contend for one SONAME and because QDMI_CONF is only accepted
/// from the process's own working directory.

#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <gtest/gtest.h>
#include <string>

namespace {

/// @brief The logical driver name this process was pointed at.
std::string driverName() {
  const char *const name = std::getenv("QRMCI_TEST_DRIVER_NAME");
  return name != nullptr ? name : "";
}

TEST(DriverFixture, TheEnvironmentNamesADriver) {
  ASSERT_FALSE(driverName().empty())
      << "QRMCI_TEST_DRIVER_NAME must be set by ctest";
}

TEST(DriverFixture, TheConfIsInTheWorkingDirectory) {
  // Fact 12: the example driver refuses a QDMI_CONF outside the CWD or $HOME.
  // If this fails, the test's WORKING_DIRECTORY property is wrong and every
  // driver test below it will fail with a misleading "not allowed" message.
  ASSERT_TRUE(std::filesystem::exists("qdmi.conf"))
      << "cwd is " << std::filesystem::current_path();
}

TEST(DriverFixture, TheDriverLoadsAndExportsTheStableEntryPoints) {
  const std::string soname = "lib" + driverName() + ".so";
  void *const handle = dlopen(soname.c_str(), RTLD_LAZY | RTLD_LOCAL);
  ASSERT_NE(handle, nullptr) << dlerror();

  // Present in every QDMI client version from 1.1 onward. A driver missing
  // one of these is not a QDMI driver at all.
  for (const char *symbol :
       {"QDMI_driver_init", "QDMI_driver_shutdown", "QDMI_session_alloc",
        "QDMI_device_create_job", "QDMI_job_submit", "QDMI_job_wait",
        "QDMI_job_get_results", "QDMI_job_free"}) {
    EXPECT_NE(dlsym(handle, symbol), nullptr) << "missing " << symbol;
  }
  dlclose(handle);
}

TEST(DriverFixture, TheDriverInitialisesAgainstItsDevice) {
  // The test that actually needed the device library and the conf. A driver
  // that loads but cannot init is a fixture that proves nothing.
  const std::string soname = "lib" + driverName() + ".so";
  void *const handle = dlopen(soname.c_str(), RTLD_LAZY | RTLD_LOCAL);
  ASSERT_NE(handle, nullptr) << dlerror();

  using DriverInitFn = int (*)();
  using DriverShutdownFn = int (*)();
  auto *const init =
      reinterpret_cast<DriverInitFn>(dlsym(handle, "QDMI_driver_init"));
  auto *const shutdown =
      reinterpret_cast<DriverShutdownFn>(dlsym(handle, "QDMI_driver_shutdown"));
  ASSERT_NE(init, nullptr);
  ASSERT_NE(shutdown, nullptr);

  EXPECT_EQ(init(), 0) << "QDMI_driver_init failed -- usually a missing or "
                          "unreadable device library named in qdmi.conf";
  shutdown();
  dlclose(handle);
}

} // namespace
