/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <algorithm>
#include <mqss/submitter/VersionRegistry.h>

namespace {
using mqss::submitter::AbiVersion;
using mqss::submitter::VersionTraits;

// Field order matches the declaration: version, then the four capability
// flags (batchJobFormat, childDevices, queueLength, retrieveJobById), then
// the four enum values. Verified against each tag's include/qdmi/*.h.
//
// There is no 1.1.0 row on purpose. The floor is 1.2.0 (Fact 2); findVersion()
// must return nullptr for 1.1.0 exactly as it does for 1.5.0. There is no
// 1.4.0 row either: it is out of scope entirely (Revision 5).
constexpr VersionTraits kOneTwoBase{
    AbiVersion{1, 2, 0}, false, false, false, false, 4, 5, 6, 9};
constexpr VersionTraits kOneThreeOneBase{
    AbiVersion{1, 3, 1}, true, true, false, false, 4, 5, 6, 10};
constexpr VersionTraits kOneThreeThree{
    AbiVersion{1, 3, 3}, true, true, true, true, 4, 5, 6, 10};

/// @brief Copy a profile row under a different version identity.
constexpr VersionTraits as(VersionTraits row, AbiVersion version) {
  row.version = version;
  return row;
}
} // namespace

// Seven identities over three profiles. 1.3.0 shares 1.2's profile -- it has
// no BATCHJOB and FORMAT_MAX == 9 -- which is the one grouping a minor-based
// scheme would get wrong.
const std::array<VersionTraits, 7> mqss::submitter::kSupportedVersions{
    kOneTwoBase,
    as(kOneTwoBase, AbiVersion{1, 2, 1}),
    as(kOneTwoBase, AbiVersion{1, 2, 2}),
    as(kOneTwoBase, AbiVersion{1, 3, 0}),
    kOneThreeOneBase,
    as(kOneThreeOneBase, AbiVersion{1, 3, 2}),
    kOneThreeThree};

const mqss::submitter::VersionTraits *
mqss::submitter::findVersion(const AbiVersion &version) noexcept {
  const auto found =
      std::ranges::find(kSupportedVersions, version, &VersionTraits::version);
  return found == kSupportedVersions.end() ? nullptr : &*found;
}
