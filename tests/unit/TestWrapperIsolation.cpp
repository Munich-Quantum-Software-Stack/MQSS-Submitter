/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file TestWrapperIsolation.cpp
/// @brief Proves the vendored wrapper and the QDMI headers under it are
///        per-version isolated: two instantiations link together, and they
///        genuinely disagree about an identically-spelled QDMI enumerator.
///
/// This TU has no active QDMI version and MUST NOT include ShimTraits.h,
/// ShimAbi.h or any QDMI header. That is the whole point: the facts under test
/// arrive as ints and bools from IsolationProbe.cpp, which is compiled once
/// per version.

#include <gtest/gtest.h>

// Two of the seven real mqss_submitter_shim_<mangled> OBJECT libraries are
// linked into this test by tests/unit/CMakeLists.txt (Task 6 compiles the
// wrapper and IsolationProbe.cpp into all seven; this test only needs two of
// them to make its point).
//
// Revision 5: this pair used to be 1.3.0/1.4.0, contrasting both FORMAT_MAX
// (9 vs 10) and the QDMI_job_get_results arity (unchanged vs 1.4.0's inserted
// program_index parameter). 1.4.0 is now out of scope, and per Fact 2 no
// entry point changes signature anywhere in the supported range, so the
// arity contrast no longer exists to test. The pair moves to 1.3.0/1.3.1 --
// still FORMAT_MAX 9 vs 10 -- which per the Revision 5 section below is now
// the ONLY isolation contrast left in the supported range, making it more
// load-bearing, not less.
namespace mqss::submitter::shim::isolation_probe {
/// @brief QDMI_PROGRAM_FORMAT_MAX as the 1.3.0 headers define it.
int v1_3_0FormatMax();
/// @brief QDMI_PROGRAM_FORMAT_MAX as the 1.3.1 headers define it.
int v1_3_1FormatMax();
} // namespace mqss::submitter::shim::isolation_probe

namespace {

using namespace mqss::submitter::shim::isolation_probe;

TEST(WrapperIsolation, TheTwoInstantiationsDisagreeOnFormatMax) {
  // The crux, and now the sole assertion this test makes.
  // QDMI_PROGRAM_FORMAT_MAX is spelled identically in both header sets and
  // means something different in each (Fact 3). If these were equal, one
  // definition of
  // ::QDMI_PROGRAM_FORMAT would have silently won and the ODR firewall would
  // be decorative.
  EXPECT_EQ(v1_3_0FormatMax(), 9);
  EXPECT_EQ(v1_3_1FormatMax(), 10);
  EXPECT_NE(v1_3_0FormatMax(), v1_3_1FormatMax());
}

} // namespace
