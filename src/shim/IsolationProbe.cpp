/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file IsolationProbe.cpp
/// @brief Exposes a couple of facts about each instantiation so a QDMI-free
///        test can prove the instantiations are genuinely distinct. Compiled
///        once per version, like the wrapper it reports on.

#include "qdmi_lib.hpp"
#include "shim/ShimAbi.h"
#include "shim/ShimNamespace.h"
#include "shim/ShimTraits.h"

// Deliberately outside MQSS_SHIM_NS: these names are assembled per version by
// the build so a single test can call into every instantiation. The macro
// paste is why they are here rather than in the versioned namespace.
#define MQSS_PROBE_CAT_INNER(a, b) a##b
#define MQSS_PROBE_CAT(a, b) MQSS_PROBE_CAT_INNER(a, b)

namespace mqss::submitter::shim::isolation_probe {

int MQSS_PROBE_CAT(MQSS_QDMI_NS, FormatMax)() {
  // Reaching into the version namespace for the QDMI enum is exactly what a
  // caller outside it must never do -- here it is the assertion.
  return static_cast<int>(
      mqss::submitter::shim::MQSS_QDMI_NS::QDMI_PROGRAM_FORMAT_MAX);
}

} // namespace mqss::submitter::shim::isolation_probe
