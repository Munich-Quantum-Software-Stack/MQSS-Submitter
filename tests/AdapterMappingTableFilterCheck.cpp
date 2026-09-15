/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Generic, fake stand-in for per-version mapping-table pattern:
// gate an entry behind a `#if` on the including TU's own "which Spec
// Version's headers are visible here" predicate, so an entry gated to a
// newer band isn't merely unused in an older TU -- its name never exists in
// that TU's token stream at all, exactly like a real QDMI enumerator a Spec
// Version's own header never declared. Compiled twice (see
// tests/CMakeLists.txt) under two fake `MQSS_FAKE_SPEC_MINOR` values to
// prove both directions generically, before Tasks 07-12 build real tables
// on top of the same pattern.

#ifndef MQSS_FAKE_SPEC_MINOR
#error "MQSS_FAKE_SPEC_MINOR must be defined (see tests/CMakeLists.txt)"
#endif

namespace {

inline constexpr int FakeAlwaysPresentValue = 1;

#if MQSS_FAKE_SPEC_MINOR >= 2
inline constexpr int FakeNewerOnlyValue = 42;
#endif

} // namespace

// Names `FakeNewerOnlyValue` unconditionally: this must compile when the
// active filter is new enough, and must fail to compile -- not merely
// evaluate to something else -- when it isn't.
int main() {
  return FakeAlwaysPresentValue == 1 && FakeNewerOnlyValue == 42 ? 0 : 1;
}
