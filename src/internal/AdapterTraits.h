/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <mqss/submitter/Version.h>

namespace mqss::submitter::internal {

/// @brief The compile-time customization point for one SpecVersion's
/// Adapter, explicitly specialized once per registered SpecVersion. The
/// primary template is intentionally left undefined: naming
/// `AdapterTraits<V>` for a SpecVersion nobody has specialized is a compile
/// error, not a silently wrong default. Specializations may share content
/// by deriving from a common base, so Spec Versions with identical headers
/// cost one line each.
template <SpecVersion Version> struct AdapterTraits;

} // namespace mqss::submitter::internal
