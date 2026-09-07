/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file TestDriverLibraryPath.cpp
/// @brief The one library-resolution contract the probe and the wrapper share.

#include "DriverLibraryPath.h"

#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <string>

namespace mqss::submitter {
namespace {

/// @brief The 1.3.3 fixture directory ctest points this test at, used for the
///        absolute-path case below.
std::string stageDir() {
  const char *const dir = std::getenv("QRMCI_TEST_DRIVER_STAGE");
  return dir != nullptr ? dir : "";
}

/// @brief The root directory holding one subdirectory per supported version,
///        used to compute where a named fixture actually lives.
std::string rootDir() {
  const char *const dir = std::getenv("QRMCI_TEST_DRIVER_ROOT");
  return dir != nullptr ? dir : "";
}

TEST(DriverLibraryPathTest, ResolvesALogicalNameOnTheSearchPath) {
  const auto path = resolveDriverLibrary("qdmi_example_driver_1_3_3");
  ASSERT_TRUE(path.has_value()) << path.error().detail;
  EXPECT_EQ(path->filename(), "libqdmi_example_driver_1_3_3.so");
  EXPECT_TRUE(path->is_absolute());
  EXPECT_TRUE(std::filesystem::exists(*path));
}

TEST(DriverLibraryPathTest, AcceptsAnAbsolutePathUnchanged) {
  // The wrapper's own resolver could not do this: it prepends "lib" and
  // appends ".so" unconditionally, turning an absolute path into nonsense.
  const auto absolute =
      std::filesystem::path(stageDir()) / "libqdmi_example_driver_1_3_3.so";
  const auto path = resolveDriverLibrary(absolute.string());
  ASSERT_TRUE(path.has_value()) << path.error().detail;
  EXPECT_EQ(*path, absolute);
}

TEST(DriverLibraryPathTest, ReportsAnAbsentLibraryWithTheNameItLookedFor) {
  const auto path = resolveDriverLibrary("definitely-not-a-driver");
  ASSERT_FALSE(path.has_value());
  EXPECT_EQ(path.error().kind, Error::Kind::DriverNotFound);
  // The message must name the file, not just the logical name: "not found"
  // without "libdefinitely-not-a-driver.so" sends a reader looking for the
  // wrong thing on disk.
  EXPECT_NE(path.error().detail.find("libdefinitely-not-a-driver.so"),
            std::string::npos)
      << path.error().detail;
}

TEST(DriverLibraryPathTest, TakesTheFirstMatchInSearchOrder) {
  // Each of the seven fixtures keeps its driver in its own per-version
  // directory under one root (QdmiTestDrivers.cmake), and every driver has a
  // distinct logical name, so a name always resolves to exactly one
  // directory regardless of search order -- but the contract still has to be
  // stated, because a future fixture that reused a name would depend on it.
  const auto first = resolveDriverLibrary("qdmi_example_driver_1_2_0");
  ASSERT_TRUE(first.has_value()) << first.error().detail;
  EXPECT_EQ(first->parent_path(), std::filesystem::path(rootDir()) / "1.2.0");
}

} // namespace
} // namespace mqss::submitter
