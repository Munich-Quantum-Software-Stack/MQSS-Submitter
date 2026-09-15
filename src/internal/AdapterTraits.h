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
/// Adapter: explicitly specialized once per registered
/// SpecVersion. The primary template is intentionally left undefined --
/// naming `AdapterTraits<V>` for a SpecVersion nobody has specialized is a
/// compile error, not a silently-wrong default. Adapter economy
/// still holds: several specializations may share their real content by
/// deriving from one another, so writing the content once and reusing it
/// across several SpecVersions costs nothing beyond a one-line
/// specialization per version.
template <SpecVersion Version> struct AdapterTraits;

} // namespace mqss::submitter::internal
