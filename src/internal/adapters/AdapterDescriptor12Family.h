/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Shared body for the 1.2.0/1.2.1/1.2.2/1.3.0 family: one client-facing
// header set, byte-identical across all four tags. Included,
// unmodified, from 4 separate .cpp files, each also including that same
// version's own real <qdmi/constants.h> and asserting against it in its own
// factory function -- deliberately not here, since clang-format's automatic
// include-reordering can't be relied on to keep a QDMI header ahead of this
// one, and a static_assert inside this shared body would then see the macros
// too late.
#pragma once

#include <internal/AdapterDescriptor.h>

namespace mqss::submitter::internal {

struct AdapterTraits12FamilyBase {
  [[nodiscard]] static AdapterDescriptor describe() {
    return AdapterDescriptor{};
  }
};

} // namespace mqss::submitter::internal
