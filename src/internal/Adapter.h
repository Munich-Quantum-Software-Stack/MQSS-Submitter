/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <internal/AdapterDescriptor.h>
#include <internal/AdapterTraits.h>
#include <mqss/submitter/Version.h>

namespace mqss::submitter::internal {

/// @brief The one Adapter template shared by every supported Spec Version:
/// shared logic (today, just delegation) parameterized on a per-version
/// traits type. Every real content difference lives in
/// `AdapterTraits<V>`'s specialization, visible
/// only inside that version's own translation unit.
template <SpecVersion V> struct Adapter {
  [[nodiscard]] static AdapterDescriptor describe() {
    return AdapterTraits<V>::describe();
  }
};

} // namespace mqss::submitter::internal
