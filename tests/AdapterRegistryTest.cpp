/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <array>
#include <gtest/gtest.h>
#include <internal/AdapterDescriptor.h>
#include <internal/AdapterRegistry.h>
#include <internal/AdapterTraits.h>
#include <internal/SupportedAdapters.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Version.h>
#include <string_view>

// A fake/minimal traits specialization, test-only, standing in for a real
// per-version traits type until real content is available. One
// specialization (for {9,0,0}) holds the real content; the other three are
// thin specializations reusing it via inheritance -- standing in for how
// the real 1.2.0/1.2.1/1.2.2/1.3.0 share a single real specialization.
namespace mqss::submitter::internal {

template <> struct AdapterTraits<SpecVersion{9, 0, 0}> {
  static constexpr std::string_view Label = "fake-shared-family";
};
template <>
struct AdapterTraits<SpecVersion{9, 0, 1}>
    : AdapterTraits<SpecVersion{9, 0, 0}> {};
template <>
struct AdapterTraits<SpecVersion{9, 0, 2}>
    : AdapterTraits<SpecVersion{9, 0, 0}> {};
template <>
struct AdapterTraits<SpecVersion{9, 1, 0}>
    : AdapterTraits<SpecVersion{9, 0, 0}> {};

} // namespace mqss::submitter::internal

namespace {

using mqss::submitter::ErrorCode;
using mqss::submitter::SpecVersion;
using mqss::submitter::SupportedSpecVersions;
using mqss::submitter::internal::AdapterDescriptor;
using mqss::submitter::internal::AdapterRegistry;
using mqss::submitter::internal::AdapterRegistryEntry;
using mqss::submitter::internal::AdapterTraits;
using mqss::submitter::internal::SupportedAdapterRegistry;

// Fake SpecVersions, standing in for the real 1.2.0/1.2.1/1.2.2/1.3.0
// family this test proves the sharing mechanism against generically.
constexpr SpecVersion FakeVersionA{9, 0, 0};
constexpr SpecVersion FakeVersionB{9, 0, 1};
constexpr SpecVersion FakeVersionC{9, 0, 2};
constexpr SpecVersion FakeVersionD{9, 1, 0};
constexpr SpecVersion FakeUnregisteredVersion{9, 9, 9};

TEST(AdapterRegistry, ResolvesARegisteredVersionToItsTraitsDescriptor) {
  const AdapterRegistry<std::string_view, 1> registry{
      std::array<AdapterRegistryEntry<std::string_view>, 1>{{
          {.version = FakeVersionA,
           .descriptor = AdapterTraits<FakeVersionA>::Label},
      }}};

  const auto result = registry.resolve(FakeVersionA);

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(*result, AdapterTraits<FakeVersionA>::Label);
}

TEST(AdapterRegistry, ReportsExactlyTheVersionsRegistered) {
  const AdapterRegistry<std::string_view, 2> registry{
      std::array<AdapterRegistryEntry<std::string_view>, 2>{{
          {.version = FakeVersionA, .descriptor = "a"},
          {.version = FakeVersionB, .descriptor = "b"},
      }}};

  const auto versions = registry.registeredVersions();

  EXPECT_EQ(versions, (std::array<SpecVersion, 2>{FakeVersionA, FakeVersionB}));
}

TEST(AdapterRegistry, ResolvingAnUnregisteredVersionIsRefused) {
  const AdapterRegistry<std::string_view, 1> registry{
      std::array<AdapterRegistryEntry<std::string_view>, 1>{{
          {.version = FakeVersionA, .descriptor = "a"},
      }}};

  const auto result = registry.resolve(FakeUnregisteredVersion);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotSupported);
}

TEST(AdapterRegistry,
     OneSharedTraitsSpecializationYieldsFourIndependentEntries) {
  const AdapterRegistry<std::string_view, 4> registry{
      std::array<AdapterRegistryEntry<std::string_view>, 4>{{
          {.version = FakeVersionA,
           .descriptor = AdapterTraits<FakeVersionA>::Label},
          {.version = FakeVersionB,
           .descriptor = AdapterTraits<FakeVersionB>::Label},
          {.version = FakeVersionC,
           .descriptor = AdapterTraits<FakeVersionC>::Label},
          {.version = FakeVersionD,
           .descriptor = AdapterTraits<FakeVersionD>::Label},
      }}};

  for (const SpecVersion &version :
       {FakeVersionA, FakeVersionB, FakeVersionC, FakeVersionD}) {
    const auto result = registry.resolve(version);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, AdapterTraits<FakeVersionA>::Label);
  }
  EXPECT_EQ(registry.registeredVersions().size(), 4U);
}

TEST(AdapterRegistry, EachSharedFamilyEntryIsIndividuallyRefusable) {
  // Only 3 of the 4 shared-family versions are registered here -- proving
  // that dropping one entry refuses only that one SpecVersion, not the
  // whole family. The shared specialization is a content optimization,
  // never a "supported as a group" shortcut.
  const AdapterRegistry<std::string_view, 3> registry{
      std::array<AdapterRegistryEntry<std::string_view>, 3>{{
          {.version = FakeVersionA,
           .descriptor = AdapterTraits<FakeVersionA>::Label},
          {.version = FakeVersionB,
           .descriptor = AdapterTraits<FakeVersionB>::Label},
          {.version = FakeVersionC,
           .descriptor = AdapterTraits<FakeVersionC>::Label},
      }}};

  EXPECT_TRUE(registry.resolve(FakeVersionA).has_value());
  EXPECT_TRUE(registry.resolve(FakeVersionB).has_value());
  EXPECT_TRUE(registry.resolve(FakeVersionC).has_value());
  const auto missing = registry.resolve(FakeVersionD);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code(), ErrorCode::NotSupported);
}

TEST(SpecVersion, SupportedSpecVersionsAgreesWithTheRealAdapterRegistry) {
  EXPECT_EQ(SupportedSpecVersions,
            SupportedAdapterRegistry.registeredVersions());
}

TEST(SpecVersion, SupportedAdapterRegistryResolvesEveryRegisteredVersion) {
  for (const SpecVersion &version : SupportedSpecVersions) {
    const auto result = SupportedAdapterRegistry.resolve(version);
    ASSERT_TRUE(result.has_value())
        << "no Adapter registered for " << version.major << "." << version.minor
        << "." << version.patch;
  }
}

TEST(SpecVersion, Version1_3_1And1_3_2ChildDeviceHandleKindsDiffer) {
  const auto v131 = SupportedAdapterRegistry.resolve({1, 3, 1});
  const auto v132 = SupportedAdapterRegistry.resolve({1, 3, 2});
  ASSERT_TRUE(v131.has_value());
  ASSERT_TRUE(v132.has_value());

  EXPECT_NE(v131->childDeviceHandleKind, v132->childDeviceHandleKind)
      << "1.3.1 and 1.3.2 must never share one AdapterTraits specialization "
         "-- their child-device handle semantics genuinely differ";
}

} // namespace
