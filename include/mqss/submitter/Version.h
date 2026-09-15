/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <array>
#include <cstdint>

namespace mqss::submitter {

/// @brief A QDMI Spec Version, identified by major/minor/patch, matched
/// exactly (patch included) rather than by range.
struct SpecVersion {
  std::uint32_t major;
  std::uint32_t minor;
  std::uint32_t patch;

  /// @brief Compares two versions for exact equality of all three fields.
  /// @param other The version to compare against.
  /// @return True if major, minor and patch all match.
  constexpr bool operator==(const SpecVersion &other) const = default;
};

/// @brief The QDMI Spec Versions this build supports, so a
/// caller can report them without catching a refusal first.
inline constexpr std::array<SpecVersion, 7> SupportedSpecVersions{{
    {.major = 1, .minor = 2, .patch = 0},
    {.major = 1, .minor = 2, .patch = 1},
    {.major = 1, .minor = 2, .patch = 2},
    {.major = 1, .minor = 3, .patch = 0},
    {.major = 1, .minor = 3, .patch = 1},
    {.major = 1, .minor = 3, .patch = 2},
    {.major = 1, .minor = 3, .patch = 3},
}};

} // namespace mqss::submitter
