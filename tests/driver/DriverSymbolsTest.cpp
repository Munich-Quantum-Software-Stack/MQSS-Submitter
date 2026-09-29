/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "DriverTestSupport.h"

#include <array>
#include <gtest/gtest.h>

namespace mqss::qdmi_driver::testing {
namespace {

constexpr std::array ClientExports{
    "QDMI_driver_init",
    "QDMI_driver_shutdown",
    "QDMI_session_alloc",
    "QDMI_session_set_parameter",
    "QDMI_session_init",
    "QDMI_session_query_session_property",
    "QDMI_session_free",
    "QDMI_device_query_device_property",
    "QDMI_device_query_site_property",
    "QDMI_device_query_operation_property",
    "QDMI_device_create_job",
    "QDMI_job_set_parameter",
    "QDMI_job_query_property",
    "QDMI_job_submit",
    "QDMI_job_cancel",
    "QDMI_job_check",
    "QDMI_job_wait",
    "QDMI_job_get_results",
    "QDMI_job_free",
};

constexpr std::array TestHookExports{
    "mqss_qdmi_driver_test_arm_checkpoint",
    "mqss_qdmi_driver_test_loader_log_size",
    "mqss_qdmi_driver_test_loader_log_entry",
    "mqss_qdmi_driver_test_reset",
};

TEST(DriverSymbols, ExportsEveryClientFunction) {
  const LoadedModule driver(MQSS_TEST_DRIVER_PATH);
  for (const char *name : ClientExports) {
    EXPECT_NE(driver.raw(name), nullptr) << name;
  }
}

TEST(DriverSymbols, ExportsReattachmentOnlyFrom133) {
  const LoadedModule driver(MQSS_TEST_DRIVER_PATH);
  EXPECT_EQ(driver.raw("QDMI_session_retrieve_job_by_id") != nullptr,
            MQSS_TEST_HAS_REATTACHMENT == 1);
}

TEST(DriverSymbols, ProductionBuildHasNoTestHooks) {
  const LoadedModule driver(MQSS_TEST_DRIVER_PATH);
  for (const char *name : TestHookExports) {
    EXPECT_EQ(driver.raw(name), nullptr) << name;
  }
}

TEST(DriverSymbols, TestHooksBuildExportsClientFunctionsAndHooks) {
  const LoadedModule driver(MQSS_TEST_DRIVER_HOOKS_PATH);
  for (const char *name : ClientExports) {
    EXPECT_NE(driver.raw(name), nullptr) << name;
  }
  for (const char *name : TestHookExports) {
    EXPECT_NE(driver.raw(name), nullptr) << name;
  }
}

} // namespace
} // namespace mqss::qdmi_driver::testing
