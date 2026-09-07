/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "DriverLibraryPath.h"

#include <cstdlib>
#include <string>
#include <vector>

namespace mqss::submitter {
namespace {

/// @brief Split a delimited string, used to walk LD_LIBRARY_PATH.
std::vector<std::string> splitString(const std::string &str,
                                     const std::string &delimiter) {
  std::vector<std::string> pieces;
  std::size_t start = 0;
  std::size_t pos = str.find(delimiter);
  while (pos != std::string::npos) {
    pieces.push_back(str.substr(start, pos - start));
    start = pos + delimiter.size();
    pos = str.find(delimiter, start);
  }
  pieces.push_back(str.substr(start));
  return pieces;
}

} // namespace

std::expected<std::filesystem::path, Error>
resolveDriverLibrary(std::string_view driverName) {
  // A name containing a separator is a path, not a logical name. The
  // wrapper's original resolver had no such case and would have formed
  // "lib/abs/path.so" -- which is why callers could not pass a path at all.
  if (driverName.find('/') != std::string_view::npos) {
    const std::filesystem::path candidate{driverName};
    std::error_code ec;
    if (std::filesystem::exists(candidate, ec)) {
      return std::filesystem::absolute(candidate, ec);
    }
    return std::unexpected(
        Error{Error::Kind::DriverNotFound, "QDMI driver library '" +
                                               std::string(driverName) +
                                               "' does not exist"});
  }

#if defined(__linux__)
  const std::string fileName = "lib" + std::string(driverName) + ".so";
#elif defined(__APPLE__)
  const std::string fileName = "lib" + std::string(driverName) + ".dylib";
#else
#error "Unsupported platform: no QDMI driver library naming convention here."
#endif

  const char *const ldLibraryPath = std::getenv("LD_LIBRARY_PATH");
  std::vector<std::string> searchPaths =
      splitString(ldLibraryPath != nullptr ? ldLibraryPath : "", ":");
  for (const char *path : {"/usr/local/lib/", "/usr/lib/", "/lib/"}) {
    searchPaths.emplace_back(path);
  }

  for (const auto &dir : searchPaths) {
    if (dir.empty()) {
      continue;
    }
    const std::filesystem::path candidate =
        std::filesystem::path(dir) / fileName;
    std::error_code ec;
    if (std::filesystem::exists(candidate, ec)) {
      return std::filesystem::absolute(candidate, ec);
    }
  }

  const bool searchedLdLibraryPath =
      ldLibraryPath != nullptr && *ldLibraryPath != '\0';
  return std::unexpected(Error{
      Error::Kind::DriverNotFound,
      "QDMI driver library '" + fileName + "' not found on " +
          (searchedLdLibraryPath ? "LD_LIBRARY_PATH or the system library paths"
                                 : "the system library paths")});
}

} // namespace mqss::submitter
