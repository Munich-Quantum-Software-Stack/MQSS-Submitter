/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <internal/AdapterDescriptor.h>
#include <internal/AdapterRegistry.h>
#include <mqss/submitter/Version.h>

namespace mqss::submitter::internal {

/// @brief The real Adapter registry: one entry per SpecVersion this build
/// supports, each resolved to the `AdapterDescriptor` that version's
/// `describeAdapter_*()` factory built. Defined in `SupportedAdapters.cpp`,
/// not this header, since building it calls into per-version-TU factory
/// functions rather than evaluating at compile time.
extern const AdapterRegistry<AdapterDescriptor, 7> SupportedAdapterRegistry;

} // namespace mqss::submitter::internal
