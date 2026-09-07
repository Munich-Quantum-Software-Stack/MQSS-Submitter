/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file ShimTraits.h
/// @brief Compile-time traits for the QDMI version this translation unit is
///        being compiled against.
///
/// The build sets QDMI_SHIM_VERSION_{MAJOR,MINOR,PATCH} per instantiation.
/// Everything else is derived, so a new version needs a CMake list entry and a
/// VersionRegistry row -- never an edit here.

#pragma once

#include "ShimNamespace.h"

#include <cstdint>

#if !defined(QDMI_SHIM_VERSION_MAJOR) || !defined(QDMI_SHIM_VERSION_MINOR) ||  \
    !defined(QDMI_SHIM_VERSION_PATCH)
#error                                                                         \
    "QdmiShim.cpp must be compiled with QDMI_SHIM_VERSION_{MAJOR,MINOR,PATCH}"
#endif

/// @brief Whether this compilation's version is at least major.minor.patch.
#define QDMI_SHIM_AT_LEAST(major, minor, patch)                                \
  ((QDMI_SHIM_VERSION_MAJOR) > (major) ||                                      \
   ((QDMI_SHIM_VERSION_MAJOR) == (major) &&                                    \
    ((QDMI_SHIM_VERSION_MINOR) > (minor) ||                                    \
     ((QDMI_SHIM_VERSION_MINOR) == (minor) &&                                  \
      (QDMI_SHIM_VERSION_PATCH) >= (patch)))))

// Preprocessor forms, for ShimAbi.h. These gate identifier *existence*, so
// they cannot be constexpr bools (Fact 6).
//
// Traits that would be true for every supported version are deliberately
// absent. The floor is 1.2.0, so QDMI_job_query_property, the timeout
// parameter on QDMI_job_wait, the neutral-atom properties and the FAILED job
// status all exist everywhere and need no gate. Do not add always-true traits
// "for symmetry" -- a trait that is never false is a branch that is never
// tested.
#define QDMI_SHIM_HAS_BATCHJOB_FORMAT QDMI_SHIM_AT_LEAST(1, 3, 1)
#define QDMI_SHIM_HAS_CHILD_DEVICES QDMI_SHIM_AT_LEAST(1, 3, 1)
#define QDMI_SHIM_HAS_QUEUE_LENGTH QDMI_SHIM_AT_LEAST(1, 3, 3)
#define QDMI_SHIM_HAS_RETRIEVE_JOB_BY_ID QDMI_SHIM_AT_LEAST(1, 3, 3)

// Revision 5 removed QDMI_SHIM_HAS_ABI_QUERY,
// QDMI_SHIM_GET_RESULTS_TAKES_PROGRAM_INDEX and QDMI_SHIM_HAS_NATIVE_BATCHING.
// All three gated a QDMI 1.4.0-only entry point
// (QDMI_driver_get_client_abi_version, the QDMI_job_get_results arity change,
// and QDMI_job_set_programs respectively); 1.4.0 is now out of scope and none
// of the seven surviving versions has any of the three.

MQSS_SHIM_NS_BEGIN

// NOTE ON QUALIFICATION -- read this before using any trait below.
//
// These names live in mqss::submitter::shim::MQSS_QDMI_NS, which expands to
// something like mqss::submitter::shim::v1_3_1. Code inside a versioned shim
// is ALREADY in that namespace, so it must name them UNQUALIFIED:
//
//     if constexpr (kHasBatchJobFormat) { ... }        // correct
//     if constexpr (shim::kHasBatchJobFormat) { ... }  // does not compile
//
// The second form names the PARENT namespace mqss::submitter::shim, where
// nothing is defined. Revision 2 of this plan made that mistake at ten sites.
// Where a name genuinely must be qualified -- from a non-versioned TU, such as
// the generated registry in Task 6 -- spell the version out in full:
// mqss::submitter::shim::v1_3_1::vtable.

/// @brief Whether QDMI_PROGRAM_FORMAT_BATCHJOB exists. Added in 1.3.1.
inline constexpr bool kHasBatchJobFormat = QDMI_SHIM_AT_LEAST(1, 3, 1);
/// @brief Whether QDMI_DEVICE_PROPERTY_CHILDDEVICES exists. Added in 1.3.1.
inline constexpr bool kHasChildDevices = QDMI_SHIM_AT_LEAST(1, 3, 1);
/// @brief Whether QDMI_DEVICE_PROPERTY_QUEUELENGTH exists. Added in 1.3.3.
inline constexpr bool kHasQueueLength = QDMI_SHIM_AT_LEAST(1, 3, 3);
/// @brief Whether QDMI_session_retrieve_job_by_id exists. Added in 1.3.3.
inline constexpr bool kHasRetrieveJobById = QDMI_SHIM_AT_LEAST(1, 3, 3);

/// @brief This instantiation's identity, for the vtable's version field.
inline constexpr std::uint32_t kVersionMajor = QDMI_SHIM_VERSION_MAJOR;
/// @brief This instantiation's minor version.
inline constexpr std::uint32_t kVersionMinor = QDMI_SHIM_VERSION_MINOR;
/// @brief This instantiation's patch version.
inline constexpr std::uint32_t kVersionPatch = QDMI_SHIM_VERSION_PATCH;

MQSS_SHIM_NS_END
