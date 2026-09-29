/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Shared body for the 1.2.0/1.2.1/1.2.2/1.3.0 family, whose client-facing
// headers are byte-identical. Included from four separate .cpp files, each of
// which also includes its own version's <qdmi/constants.h> and asserts
// against it in its own factory function. The asserts are not here because
// clang-format's include reordering cannot be relied on to keep the QDMI
// header ahead of this one, so a static_assert in this file could see the
// macros too late.
#pragma once

#include <internal/AdapterDescriptor.h>

namespace mqss::submitter::internal {

struct AdapterTraits12FamilyBase {
  [[nodiscard]] static AdapterDescriptor describe() {
    return AdapterDescriptor{};
  }
};

} // namespace mqss::submitter::internal
