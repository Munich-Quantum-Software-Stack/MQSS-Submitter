/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <format>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Version.h>

namespace mqss::submitter::internal {

/// @brief One registry entry: binds a single, exactly-matched SpecVersion to
/// whatever Descriptor its `AdapterTraits` specialization produced. Two
/// entries may carry an identical Descriptor -- that's "one
/// traits specialization, several registry entries" shared-header-family
/// economy, not a bug.
template <typename Descriptor> struct AdapterRegistryEntry {
  SpecVersion version;
  Descriptor descriptor;
};

/// @brief A fixed-size table mapping exact SpecVersions to the Descriptor
/// their `AdapterTraits` specialization produced. Every entry is
/// listed explicitly at construction: there is no implicit iteration over
/// "all versions" and no self-registration, so an Adapter can never
/// silently vanish from a static build.
template <typename Descriptor, std::size_t N> class AdapterRegistry {
public:
  using Entry = AdapterRegistryEntry<Descriptor>;

  /// @brief Constructs a registry from its explicit entry list.
  /// @param entries Every SpecVersion this registry supports, paired with
  /// its Descriptor.
  constexpr explicit AdapterRegistry(std::array<Entry, N> entries)
      : entries_(entries) {}

  /// @brief Resolves `version` to its registered Descriptor.
  /// @param version The SpecVersion to resolve, matched exactly.
  /// @return The registered Descriptor, or a refusal naming the
  /// unmatched version if no entry matches exactly -- never the nearest
  /// older entry.
  [[nodiscard]] std::expected<Descriptor, Error>
  resolve(const SpecVersion &version) const {
    const auto it = std::ranges::find(entries_, version, &Entry::version);
    if (it == entries_.end()) {
      return std::unexpected(
          Error{ErrorCode::NotSupported,
                std::format("no Adapter registered for Spec Version {}.{}.{}",
                            version.major, version.minor, version.patch)});
    }
    return it->descriptor;
  }

  /// @brief Reports exactly the SpecVersions this registry holds an entry
  /// for.
  /// @return Every registered SpecVersion, in registration order.
  [[nodiscard]] constexpr std::array<SpecVersion, N>
  registeredVersions() const {
    std::array<SpecVersion, N> versions{};
    std::ranges::transform(entries_, versions.begin(), &Entry::version);
    return versions;
  }

private:
  std::array<Entry, N> entries_;
};

} // namespace mqss::submitter::internal
