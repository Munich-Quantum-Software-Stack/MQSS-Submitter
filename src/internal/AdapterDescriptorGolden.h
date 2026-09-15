/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <internal/AdapterDescriptor.h>
#include <string>

namespace mqss::submitter::internal {

/// @brief Deterministically prints every `AdapterDescriptor` field, one per
/// line, so a golden-file diff catches any accidental change to a
/// per-version mapping table.
[[nodiscard]] std::string toGoldenString(const AdapterDescriptor &descriptor);

} // namespace mqss::submitter::internal
