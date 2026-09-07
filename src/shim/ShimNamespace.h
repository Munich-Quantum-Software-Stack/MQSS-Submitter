/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file ShimNamespace.h
/// @brief Names the per-instantiation namespace that every version-dependent
///        declaration lives in, and prepares global scope so QDMI's own C
///        headers can be included inside it.
///
/// The build compiles the wrapper and the shim once per supported QDMI
/// version, passing -DMQSS_QDMI_NS=v1_2_0 (and so on). Three things force this:
///
/// 1. The vendored wrapper declares QDMIDriverLibrary, QdmiDispatch and its
///    function-pointer aliases at global scope. Seven copies would be seven
///    duplicate external definitions.
/// 2. ShimAbi.h and ShimTraits.h define inline constexpr objects whose values
///    differ per version. Sharing a namespace across instantiations would make
///    those an undiagnosable ODR violation.
/// 3. QDMI's own C headers define same-named global types whose enumerators
///    differ across the supported range -- QDMI_PROGRAM_FORMAT_MAX is 9 up to
///    1.3.0 and 10 from 1.3.1. Firewalling only our declarations would leave
///    ::QDMI_PROGRAM_FORMAT doubly defined underneath them.
///
/// ShimVtable.h is deliberately NOT in this namespace: it is the shared,
/// QDMI-free boundary, and exactly one definition of it is what everything
/// above the shims links against.

#pragma once

#if !defined(MQSS_QDMI_NS)
#error                                                                         \
    "This header is only for per-version sources; compile with -DMQSS_QDMI_NS=<tag>"
#endif

// --- Global pre-includes ---------------------------------------------------
//
// Every standard header reachable from <qdmi/client.h> and <qdmi/constants.h>,
// included here at GLOBAL scope so that the namespace-scoped inclusion below
// is a no-op against these headers' own include guards.
//
// This list is audited at configure time against the populated QDMI header
// sets (cmake/QdmiShims.cmake). Do not shorten it, and if a QDMI release adds
// an include, extend this block and the audit allowlist together.
#include <cstddef>
#include <stddef.h>

/// @brief Opens the per-instantiation namespace. Place after all #includes.
#define MQSS_SHIM_NS_BEGIN namespace mqss::submitter::shim::MQSS_QDMI_NS {
/// @brief Closes the per-instantiation namespace.
#define MQSS_SHIM_NS_END }

/// @brief Opens the per-instantiation namespace for QDMI's own C declarations.
///
/// Wrap EVERY \#include <qdmi/...> in the codebase between this and
/// MQSS_SHIM_QDMI_END. No QDMI header may be included at global scope in any
/// translation unit -- that is a Global Constraint of this plan, and Task 6
/// enforces it mechanically.
///
/// Note what this does and does not buy. QDMI's *types* become version-private:
/// each instantiation gets its own QDMI_Job, QDMI_STATUS and property enums,
/// so the differing enumerator values can no longer collide. QDMI's
/// *functions* do not: client.h declares them extern "C", and an extern "C"
/// declaration keeps its unmangled linkage name whatever namespace encloses
/// it. Two instantiations declaring QDMI_job_get_results with different
/// arities is ill-formed-NDR under [dcl.link]/6 either way.
///
/// That is harmless here for exactly one reason: those prototypes are never
/// ODR-used. Every call goes through a dlsym-loaded function pointer, so no
/// reference to a QDMI C symbol is ever emitted and the conflicting
/// declarations never reach the linker. Task 6 checks this with nm. If you
/// ever call a QDMI entry point directly rather than through QdmiDispatch,
/// you have broken the invariant and the build will tell you.
#define MQSS_SHIM_QDMI_BEGIN namespace mqss::submitter::shim::MQSS_QDMI_NS {
/// @brief Closes the per-instantiation namespace for QDMI C declarations.
#define MQSS_SHIM_QDMI_END }
