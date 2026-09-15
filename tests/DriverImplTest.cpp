/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Instrumented fake Driver (tests/fixtures/InstrumentedDriver.cpp) rather than
// the real vendored example Driver: the real example Driver
// has no way to expose its own internal call counts, so these three
// requirements need a test double instead.

#include "fixtures/ScopedQdmiConf.h"

#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <internal/DriverImpl.h>
#include <memory>
#include <mqss/submitter/Error.h>

namespace {

using mqss::submitter::ErrorCode;
using mqss::submitter::internal::DriverImpl;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

struct InstrumentedDriverCounters {
  int sessionAllocCount;
  int sessionSetParameterCount;
  int sessionInitCount;
  int sessionFreeCount;
  int driverInitCount;
  int driverShutdownCount;
  bool sessionWasFreedBeforeShutdown;
};

// True only if the instrumented Driver library is already mapped into this
// process -- the direct way to observe that `dlclose` in `DriverImpl`'s
// destructor actually ran and dropped the last reference.
// `RTLD_NOLOAD` never itself loads the library, and the symmetric
// `dlclose` below never itself unloads it (dlopen/dlclose are refcounted),
// so this check has no side effect on what it observes.
bool instrumentedDriverIsLoaded() {
  void *handle =
      dlopen(kInstrumentedDriverPath, RTLD_NOW | RTLD_NOLOAD); // NOLINT
  if (handle == nullptr) {
    return false;
  }
  dlclose(handle);
  return true;
}

// Only meaningful while some reference keeps the library mapped; returns a
// zeroed-out result otherwise.
InstrumentedDriverCounters instrumentedDriverCounters() {
  void *handle =
      dlopen(kInstrumentedDriverPath, RTLD_NOW | RTLD_NOLOAD); // NOLINT
  if (handle == nullptr) {
    return InstrumentedDriverCounters{};
  }
  using CountersFn = const InstrumentedDriverCounters *(*)();
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto getCounters = reinterpret_cast<CountersFn>(
      dlsym(handle, "mqss_test_instrumented_driver_counters"));
  const InstrumentedDriverCounters result = *getCounters();
  dlclose(handle);
  return result;
}

TEST(DriverImpl, LoadResolvesADeviceNamedByTheInstrumentedDriver) {
  const auto result = DriverImpl::load(kInstrumentedDriverPath);

  ASSERT_TRUE(result.has_value());
  ASSERT_EQ((*result)->devices().size(), 1U);
  EXPECT_EQ((*result)->devices().front().name, "Instrumented Fake Device");
}

TEST(DriverImpl, LoadingTheSamePathTwiceInitializesTheSessionOnlyOnce) {
  const auto first = DriverImpl::load(kInstrumentedDriverPath);
  ASSERT_TRUE(first.has_value());
  const auto second = DriverImpl::load(kInstrumentedDriverPath);
  ASSERT_TRUE(second.has_value());

  EXPECT_EQ(first->get(), second->get());
  EXPECT_EQ(instrumentedDriverCounters().sessionInitCount, 1);
  EXPECT_EQ(instrumentedDriverCounters().driverInitCount, 1);
}

TEST(DriverImpl,
     IntermediateHandleGoingOutOfScopeWithALiveDerivedHandleDoesNotUnload) {
  std::shared_ptr<DriverImpl> keepAlive;
  {
    const auto result = DriverImpl::load(kInstrumentedDriverPath);
    ASSERT_TRUE(result.has_value());
    keepAlive = *result; // stands in for a Device/Job/Result derived handle.
  } // The `expected`'s own shared_ptr goes out of scope here.

  EXPECT_TRUE(instrumentedDriverIsLoaded());
  EXPECT_EQ(instrumentedDriverCounters().sessionFreeCount, 0);

  keepAlive.reset();

  EXPECT_FALSE(instrumentedDriverIsLoaded());
}

TEST(DriverImpl, LastHandleDroppingUnloadsInTheRequiredOrder) {
  // Held open independently of `DriverImpl`, purely so the library stays
  // mapped -- and its counters readable -- after `DriverImpl`'s own
  // `dlclose` runs, letting this test observe the exact call sequence.
  void *keepMapped =
      dlopen(kInstrumentedDriverPath, RTLD_NOW | RTLD_LOCAL); // NOLINT
  ASSERT_NE(keepMapped, nullptr);

  {
    const auto result = DriverImpl::load(kInstrumentedDriverPath);
    ASSERT_TRUE(result.has_value());
  }

  const auto counters = instrumentedDriverCounters();
  EXPECT_EQ(counters.sessionFreeCount, 1);
  EXPECT_EQ(counters.driverShutdownCount, 1);
  EXPECT_TRUE(counters.sessionWasFreedBeforeShutdown);

  dlclose(keepMapped);
  EXPECT_FALSE(instrumentedDriverIsLoaded());
}

TEST(DriverImpl, OpeningANonexistentPathIsRefusedWithLibNotFound) {
  const auto result = DriverImpl::load("/nonexistent/path/to/driver.so");

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::LibNotFound);
}

TEST(DriverImpl, DescriptorMatchesTheMatchedSpecVersion) {
  ScopedQdmiConf conf;
  const auto driver = DriverImpl::load(kExampleDriverV133Path);
  ASSERT_TRUE(driver.has_value());

  EXPECT_TRUE((*driver)->descriptor().hasQueueLength);
  EXPECT_EQ((*driver)->descriptor().devicePropertyQueueLength, 17);
}

TEST(DriverImpl, OpeningAnExistingNonLibraryFileIsRefusedWithInvalidArgument) {
  const std::filesystem::path garbage =
      std::filesystem::temp_directory_path() /
      "mqss-submitter-driver-impl-test-garbage.txt";
  {
    std::ofstream file(garbage);
    file << "not a shared library";
  }

  const auto result = DriverImpl::load(garbage);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
  std::filesystem::remove(garbage);
}

} // namespace
