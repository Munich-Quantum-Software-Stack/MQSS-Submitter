/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <gtest/gtest.h>
#include <mqss/submitter/VersionRegistry.h>

namespace mqss::submitter {

TEST(VersionRegistryTest, HoldsExactlyTheSevenSupportedVersions) {
  ASSERT_EQ(kSupportedVersions.size(), 7U);
  EXPECT_EQ(kSupportedVersions.front().version, (AbiVersion{1, 2, 0}));
  EXPECT_EQ(kSupportedVersions.back().version, (AbiVersion{1, 3, 3}));
}

TEST(VersionRegistryTest, RejectsTheUnsupportedOneOneFloor) {
  // 1.1.0 is a real QDMI release and is deliberately NOT supported: it changed
  // QDMI_job_wait's arity and lacks QDMI_job_query_property (Fact 2). It must
  // be refused like any other unknown, not silently approximated to 1.2.0.
  EXPECT_EQ(findVersion(AbiVersion{1, 1, 0}), nullptr);
}

TEST(VersionRegistryTest, RejectsAnythingUnknown) {
  // No inference, no nearest-lower fallback: a version we have not compiled a
  // shim for cannot be driven, and guessing at an ABI is exactly the failure
  // this design exists to prevent.
  for (const auto &unknown : {AbiVersion{1, 3, 4}, AbiVersion{1, 5, 0},
                              AbiVersion{2, 0, 0}, AbiVersion{1, 0, 0}}) {
    EXPECT_EQ(findVersion(unknown), nullptr)
        << "accepted " << toString(unknown);
  }
}

TEST(VersionRegistryTest, OneThreeZeroGroupsWithOneTwo) {
  // 1.3.0 has no BATCHJOB and FORMAT_MAX == 9, exactly like 1.2.x. A
  // minor-based grouping would put it with 1.3.1+ and silently emit a format
  // constant it has never heard of.
  const auto *oneTwoTwo = findVersion(AbiVersion{1, 2, 2});
  const auto *oneThreeZero = findVersion(AbiVersion{1, 3, 0});
  EXPECT_EQ(oneThreeZero->hasBatchJobFormat, oneTwoTwo->hasBatchJobFormat);
  EXPECT_FALSE(oneThreeZero->hasBatchJobFormat);
  EXPECT_TRUE(findVersion(AbiVersion{1, 3, 1})->hasBatchJobFormat);
}

TEST(VersionRegistryTest, CapabilitiesAppearAtTheirDocumentedVersions) {
  // The 1.1.0 contrast this test once opened with dereferenced
  // findVersion(AbiVersion{1, 1, 0}), which the very definition of findVersion
  // returns nullptr for -- a guaranteed null dereference. Removed in
  // Revision 5; RejectsTheUnsupportedOneOneFloor is the sole assertion about
  // 1.1 now. hasNativeBatching and hasAbiQuery were 1.4.0-only traits, also
  // removed in Revision 5 along with 1.4.0 itself.
  EXPECT_FALSE(findVersion(AbiVersion{1, 3, 2})->hasRetrieveJobById);
  EXPECT_TRUE(findVersion(AbiVersion{1, 3, 3})->hasRetrieveJobById);
}

} // namespace mqss::submitter
