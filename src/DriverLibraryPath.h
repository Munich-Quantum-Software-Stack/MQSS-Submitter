/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file DriverLibraryPath.h
/// @brief The single contract for turning a configured driver name into a
///        library path.
///
/// Extracted from the wrapper's loader so the probe and the loader can never
/// disagree about which file they are talking about. A probe that reported on
/// a different file than the one subsequently loaded would be worse than no
/// probe at all.

#pragma once

#include <expected>
#include <filesystem>
#include <mqss/submitter/ISubmitter.h>
#include <string_view>

namespace mqss::submitter {

/// @brief Resolve a configured driver name to an existing library file.
/// @param driverName Either a logical name -- resolved to `lib<name>.so` and
///        searched along LD_LIBRARY_PATH then the system directories -- or a
///        path containing a separator, which is used as given.
/// @return The absolute path to an existing file, or DriverNotFound naming
///         the file that was looked for.
[[nodiscard]] std::expected<std::filesystem::path, Error>
resolveDriverLibrary(std::string_view driverName);

} // namespace mqss::submitter
