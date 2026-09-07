/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file ShimAbi.h
/// @brief Per-version constant and function-pointer-type aliases.
///
/// This is the ONLY file permitted to use #if on QDMI identifiers.
///
/// It exists because `if constexpr` cannot carry the load alone: in a
/// non-template context a discarded branch is still parsed and name-looked-up,
/// so `if constexpr (kHasBatchJobFormat) { ... QDMI_PROGRAM_FORMAT_BATCHJOB ...
/// }` fails to compile on 1.2, where that identifier does not exist. Confining
/// #if to a header of always-defined aliases lets the shim body and the
/// vendored wrapper stay linear C++ over the constexpr traits in ShimTraits.h.
///
/// A constant absent from this compilation's headers aliases to a value the
/// shim never emits, guarded by the matching trait.

#pragma once

// ShimNamespace.h FIRST: it pre-includes, at global scope, the standard
// headers QDMI's C headers reach for, which is what makes the namespaced
// inclusion below a guard no-op rather than a relocation of libc into
// mqss::submitter::shim::vX_Y_Z. See Fact 14.
#include "ShimNamespace.h"
#include "ShimTraits.h"

#include <cstddef>

MQSS_SHIM_QDMI_BEGIN
#include <qdmi/client.h>
#include <qdmi/constants.h>
MQSS_SHIM_QDMI_END

MQSS_SHIM_NS_BEGIN

// --- Program formats -------------------------------------------------------

#if QDMI_SHIM_HAS_BATCHJOB_FORMAT
inline constexpr int kProgramFormatBatchJob = QDMI_PROGRAM_FORMAT_BATCHJOB;
#else
/// Never emitted: kHasBatchJobFormat is false in this compilation.
inline constexpr int kProgramFormatBatchJob = -1;
#endif

// Present in every supported version (they arrived in 1.2.0, the floor), so
// these need no #if and no matching trait. They are aliased here anyway so the
// shim body names one vocabulary rather than mixing QDMI identifiers with
// alias identifiers.
inline constexpr int kProgramFormatQpy = QDMI_PROGRAM_FORMAT_QPY;
inline constexpr int kProgramFormatIqmJson = QDMI_PROGRAM_FORMAT_IQMJSON;
inline constexpr int kDevicePropertySupportedFormats =
    QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS;

// --- Job status ------------------------------------------------------------

/// Present from 1.2.0, so unconditional. (Under the old 1.1.0 floor this
/// needed an #if and a fallback; dropping 1.1 removed both.)
inline constexpr int kJobStatusFailed = QDMI_JOB_STATUS_FAILED;

// Revision 5: there used to be a "entry points whose signature changed"
// section here, aliasing QDMI_job_get_results's type behind a
// JobGetResultsFn/callJobGetResults adapter because the now-dropped QDMI
// 1.4.0 inserted a program_index parameter into it. Per Fact 2, across the
// seven surviving versions [1.2.0, 1.3.3] QDMI_job_get_results has one
// identical signature, exactly like every other entry point the wrapper
// resolves. The wrapper calls it directly; there is nothing left to alias.

MQSS_SHIM_NS_END
