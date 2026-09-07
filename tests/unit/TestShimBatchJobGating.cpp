/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file TestShimBatchJobGating.cpp
/// @brief Covers the FALSE side of `if constexpr (kHasBatchJobFormat)`,
///        which nothing else at unit level exercises: TestQdmiEnumMapping.cpp
///        compiles shim/ShimEnumMapping.h only against
///        QRMCI_QDMI_PRIMARY_VERSION (1.3.3, where the trait is true -- see
///        cmake/DependenciesVersion.cmake), and Task 7's own build steps only
///        proved the 1.2.0 instantiation COMPILES, never checked what it
///        RETURNS.
///
///        This file is scoped to the pure, QDMI-free-result logic that is
///        already buildable today: mapCircuitFormat(), toQdmiFormat() and
///        supportsFormat(). End-to-end coverage of the rest of the vtable
///        body -- openSession(), submitJob(), collectJob() -- is deferred by
///        design to Task 11, which drives one process per version against
///        real drivers.
///
///        tests/unit/CMakeLists.txt compiles THIS translation unit a second
///        time against QDMI 1.2.0 (MQSS_QDMI_NS=v1_2_0,
///        QDMI_SHIM_VERSION_{MAJOR,MINOR,PATCH}=1,2,0), separately from the
///        copy every shim target compiles for its own build, so
///        mapCircuitFormat()/toQdmiFormat() below are the 1.2.0
///        instantiation -- the same technique TestQdmiEnumMapping.cpp uses
///        for the primary version.
///
///        supportsFormat() cannot be reached that way: it has internal
///        linkage inside QdmiShim.cpp's anonymous namespace, reachable only
///        through ShimVtable. Proving it agrees with the two functions above
///        means going through the real vtable of two actual shim targets --
///        the same technique TestWrapperIsolation.cpp uses to link real
///        mqss_submitter_shim_<mangled> OBJECT libraries into a QDMI-free
///        gtest binary. ShimVtable.h is QDMI-free and safe to include
///        directly here; ShimTraits.h/ShimAbi.h/any QDMI header must never be
///        included from a TU with no version macros -- that trips the
///        #error guard by design, so this file reaches those two shims'
///        vtable() only through the same kind of fully-qualified extern
///        declaration shim/ShimRegistry.cpp.in itself uses.

#include "ShimVtable.h"
#include "shim/ShimEnumMapping.h"

#include <gtest/gtest.h>
#include <optional>

// Declared, not included: v1_2_0::vtable() and v1_3_1::vtable() are defined
// in QdmiShim.cpp, compiled into the real mqss_submitter_shim_1_2_0 and
// mqss_submitter_shim_1_3_1 OBJECT libraries this target links against.
// Fully-qualified and hardcoded (not built from the MQSS_QDMI_NS macro) on
// purpose: this declaration names the OTHER shim's namespace too
// (v1_3_1), which this TU's own MQSS_QDMI_NS (v1_2_0) cannot spell, exactly
// like ShimRegistry.cpp.in's own per-shim declarations.
namespace mqss::submitter::shim::v1_2_0 {
const ::mqss::submitter::ShimVtable *vtable();
}
namespace mqss::submitter::shim::v1_3_1 {
const ::mqss::submitter::ShimVtable *vtable();
}

namespace mqss::submitter::test {

// This TU's own MQSS_QDMI_NS is v1_2_0 (tests/unit/CMakeLists.txt), so this
// brings the 1.2.0 instantiation of mapCircuitFormat()/toQdmiFormat()/
// kProgramFormatBatchJob into scope unqualified -- the same pattern
// TestQdmiEnumMapping.cpp uses for its own (primary-version) instantiation.
using namespace mqss::submitter::shim::MQSS_QDMI_NS; // NOLINT

TEST(ShimBatchJobGatingTest, MapCircuitFormatIsUnknownAt1_2_0) {
  // QDMI 1.2.0 headers have no QDMI_PROGRAM_FORMAT_BATCHJOB identifier at
  // all; kProgramFormatBatchJob is the ShimAbi.h alias that stands in for it
  // here, and is -1 in exactly this compilation (ShimAbi.h's #else branch).
  EXPECT_EQ(mapCircuitFormat(kProgramFormatBatchJob), CircuitFormat::Unknown);
}

TEST(ShimBatchJobGatingTest, ToQdmiFormatIsNulloptAt1_2_0) {
  // Not QDMI_PROGRAM_FORMAT_MAX: that sentinel's value differs across the
  // supported range and cannot mean "unsupported" across the seam (see
  // ShimEnumMapping.h and TestQdmiEnumMapping.cpp).
  EXPECT_EQ(toQdmiFormat(CircuitFormat::BatchJob), std::nullopt);
}

TEST(ShimBatchJobGatingTest, SupportsFormatDisagreesAcrossTheVersionBoundary) {
  // The real vtables, not the header's inline functions: this is the first
  // test of any ShimVtable member, and it is the gate Task 11's
  // RefusesAFormatItsVersionCannotExpress integration test (plan line 4161)
  // traces straight back to.
  EXPECT_FALSE(mqss::submitter::shim::v1_2_0::vtable()->supportsFormat(
      CircuitFormat::BatchJob));
  EXPECT_TRUE(mqss::submitter::shim::v1_3_1::vtable()->supportsFormat(
      CircuitFormat::BatchJob));
}

} // namespace mqss::submitter::test
