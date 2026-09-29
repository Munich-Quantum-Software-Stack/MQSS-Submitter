/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <filesystem>
#include <system_error>
#include <utility>

namespace mqss::submitter::testing::fixtures {

/// Removes a temporary file or directory tree when the test that made it
/// ends, including through a failed ASSERT_*. Removal errors are ignored: a
/// destructor must not throw, and a leftover temporary file fails no test.
class ScopedTempPath {
public:
  explicit ScopedTempPath(std::filesystem::path path)
      : path_(std::move(path)) {}
  ScopedTempPath(const ScopedTempPath &) = delete;
  ScopedTempPath &operator=(const ScopedTempPath &) = delete;
  ScopedTempPath(ScopedTempPath &&) = delete;
  ScopedTempPath &operator=(ScopedTempPath &&) = delete;
  ~ScopedTempPath() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }

  [[nodiscard]] const std::filesystem::path &path() const { return path_; }

private:
  std::filesystem::path path_;
};

} // namespace mqss::submitter::testing::fixtures
