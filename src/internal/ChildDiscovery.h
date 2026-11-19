/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstddef>
#include <expected>
#include <functional>
#include <internal/DeviceProperties.h>
#include <mqss/submitter/Error.h>
#include <optional>
#include <span>
#include <vector>

namespace mqss::submitter::internal {

/// @brief What discovery decided for one `DEVICES` entry.
struct ChildLinks {
  /// @brief The index of the Parent Device whose accepted list claims this
  /// entry; empty for a top-level Device.
  std::optional<std::size_t> parent;
  /// @brief The indices of this Device's Child Devices, in the Driver's
  /// `CHILDDEVICES` order; empty when it has none.
  std::vector<std::size_t> children;
  /// @brief Why this Device's child list is unusable: the mapped status of
  /// a failing query, or `ErrorCode::NotSupported` naming the broken part
  /// of the Child Device rule.
  std::optional<Error> childrenError;
};

/// @brief Reads `CHILDDEVICES` of the `DEVICES` entry at `index` with a
/// checked list read.
using ReadChildrenFn =
    std::function<std::expected<std::vector<void *>, ListReadError>(
        std::size_t index)>;

/// @brief Applies the Child Device rule to every entry of `devices` (the
/// Driver's `QDMI_SESSION_PROPERTY_DEVICES`, in order).
///
/// A Device's `CHILDDEVICES` list is accepted only if it satisfies all four
/// parts of the rule:
///  1. It holds client `QDMI_Device` handles.
///  2. Every handle it holds is also listed in `DEVICES`.
///  3. It is well formed: its byte size is a multiple of the handle size and
///     is the same on both calls, and it holds no null handle, no repeated
///     handle, no handle to the Device itself, and no handle that `DEVICES`
///     lists more than once.
///  4. The hierarchy is one level deep with one parent per child: no listed
///     handle is also claimed by another list that satisfies parts 1-3, and
///     no listed handle has a non-empty list of its own that satisfies them.
///
/// Discovery runs in four steps: collect each list, check each list on its
/// own (parts 1-3), check the surviving lists against each other (part 4),
/// and commit the accepted ones. It compares pointers only and never
/// dereferences a handle, so the result does not depend on the order of
/// `devices`. A status of `QDMI_ERROR_NOTSUPPORTED` or an empty list means no
/// children; a malformed answer breaks part 3.
/// @param devices The Driver's Devices, in `DEVICES` order.
/// @param readChildren Reads one entry's `CHILDDEVICES`.
/// @return One `ChildLinks` per entry of `devices`, at the same index.
[[nodiscard]] std::vector<ChildLinks>
discoverChildren(std::span<void *const> devices,
                 const ReadChildrenFn &readChildren);

} // namespace mqss::submitter::internal
