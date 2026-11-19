/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// ScopedTempPath must remove its path when the test that made it stops
// early, as it does at a failed ASSERT_*. Each helper below owns a guard and
// stops at a fatal failure before its last statement. EXPECT_FATAL_FAILURE
// absorbs that one failure, and the test then checks that the path is gone.

#include "fixtures/ScopedTempPath.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest-spi.h>
#include <gtest/gtest.h>
#include <string>
#include <unistd.h>

namespace {

using mqss::submitter::testing::fixtures::ScopedTempPath;

constexpr const char *kFileLeaf = "mqss-scoped-temp-path-test-file";
constexpr const char *kDirectoryLeaf = "mqss-scoped-temp-path-test-dir";

// Unique to this process, so parallel test runs never share a path.
std::filesystem::path tempPathFor(const std::string &leaf) {
  return std::filesystem::temp_directory_path() /
         (leaf + "-" + std::to_string(getpid()));
}

void makeFileThenStopEarly(const std::filesystem::path &path) {
  const ScopedTempPath guard{path};
  {
    std::ofstream file(guard.path());
    file << "left behind unless the guard removes it";
  }
  ASSERT_TRUE(std::filesystem::exists(guard.path()));
  FAIL() << "stopping early";
  // Never reached: cleanup placed after an ASSERT_* is skipped when the
  // assertion fails, which is why the guard exists.
  std::filesystem::remove(guard.path());
}

void makeDirectoryTreeThenStopEarly(const std::filesystem::path &path) {
  const ScopedTempPath guard{path};
  std::filesystem::create_directories(guard.path() / "nested");
  {
    std::ofstream file(guard.path() / "nested" / "file.txt");
    file << "left behind unless the guard removes it";
  }
  ASSERT_TRUE(std::filesystem::exists(guard.path() / "nested" / "file.txt"));
  FAIL() << "stopping early";
  // Never reached: cleanup placed after an ASSERT_* is skipped when the
  // assertion fails, which is why the guard exists.
  std::filesystem::remove_all(guard.path());
}

TEST(ScopedTempPath, RemovesAFileWhenTheTestStopsEarly) {
  EXPECT_FATAL_FAILURE(makeFileThenStopEarly(tempPathFor(kFileLeaf)),
                       "stopping early");

  EXPECT_FALSE(std::filesystem::exists(tempPathFor(kFileLeaf)));
}

TEST(ScopedTempPath, RemovesADirectoryTreeWhenTheTestStopsEarly) {
  EXPECT_FATAL_FAILURE(
      makeDirectoryTreeThenStopEarly(tempPathFor(kDirectoryLeaf)),
      "stopping early");

  EXPECT_FALSE(std::filesystem::exists(tempPathFor(kDirectoryLeaf)));
}

} // namespace
