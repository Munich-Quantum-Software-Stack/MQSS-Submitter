/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Runs against the InstrumentedDriver double
// (tests/fixtures/InstrumentedDriver.cpp) rather than the real vendored
// example Driver, because the checks here (one session per canonical path,
// unloading only with the last handle, and the unload order) need call counts
// that the real example Driver does not expose.

#include "fixtures/InstrumentedScenarioControl.h"
#include "fixtures/ScopedQdmiConf.h"
#include "fixtures/ScopedTempPath.h"

#include <dlfcn.h>
#include <expected>
#include <filesystem>
#include <fstream>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <internal/DriverImpl.h>
#include <memory>
#include <mqss/submitter/Error.h>
#include <string>

namespace {

using mqss::submitter::ErrorCode;
using mqss::submitter::internal::DriverImpl;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::liveInstrumentedCounters;
using mqss::submitter::testing::fixtures::mappedInstrumentedCounters;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;
using mqss::submitter::testing::fixtures::ScopedTempPath;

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
  const auto counters = mappedInstrumentedCounters();
  ASSERT_TRUE(counters.has_value());
  EXPECT_EQ(counters->sessionInitCount, 1);
  EXPECT_EQ(counters->driverInitCount, 1);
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
  const auto counters = mappedInstrumentedCounters();
  ASSERT_TRUE(counters.has_value());
  EXPECT_EQ(counters->sessionFreeCount, 0);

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
  const auto *counters = liveInstrumentedCounters(keepMapped);
  ASSERT_NE(counters, nullptr);

  {
    const auto result = DriverImpl::load(kInstrumentedDriverPath);
    ASSERT_TRUE(result.has_value());
  }

  EXPECT_EQ(counters->sessionFreeCount, 1);
  EXPECT_EQ(counters->driverShutdownCount, 1);
  EXPECT_TRUE(counters->sessionWasFreedBeforeShutdown);

  dlclose(keepMapped);
  EXPECT_FALSE(instrumentedDriverIsLoaded());
}

TEST(DriverImpl, OpeningANonexistentPathIsRefusedWithLibNotFound) {
  const auto result = DriverImpl::load("/nonexistent/path/to/driver.so");

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::LibNotFound);
}

TEST(DriverImpl, APathThatCannotBeResolvedIsAnErrorNotAnException) {
  // A symlink loop makes std::filesystem report ELOOP, which the throwing
  // overloads turn into a filesystem_error.
  const ScopedTempPath dir{std::filesystem::temp_directory_path() /
                           "mqss-submitter-driverimpl-symlink-loop"};
  std::filesystem::remove_all(dir.path());
  std::filesystem::create_directories(dir.path());
  std::filesystem::create_symlink(dir.path() / "b.so", dir.path() / "a.so");
  std::filesystem::create_symlink(dir.path() / "a.so", dir.path() / "b.so");

  std::expected<std::shared_ptr<DriverImpl>, mqss::submitter::Error> result{
      std::unexpected(mqss::submitter::Error{ErrorCode::Fatal, "not run"})};
  EXPECT_NO_THROW(result = DriverImpl::load(dir.path() / "a.so"));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::LibNotFound);
  EXPECT_NE(result.error().message().find("a.so"), std::string::npos);
}

TEST(DriverImpl, DescriptorMatchesTheMatchedSpecVersion) {
  ScopedQdmiConf conf;
  const auto driver = DriverImpl::load(kExampleDriverV133Path);
  ASSERT_TRUE(driver.has_value());

  EXPECT_TRUE((*driver)->descriptor().hasQueueLength);
  EXPECT_EQ((*driver)->descriptor().devicePropertyQueueLength, 17);
}

TEST(DriverImpl, OpeningAnExistingNonLibraryFileIsRefusedWithInvalidArgument) {
  const ScopedTempPath garbage{std::filesystem::temp_directory_path() /
                               "mqss-submitter-driver-impl-test-garbage.txt"};
  {
    std::ofstream file(garbage.path());
    file << "not a shared library";
  }

  const auto result = DriverImpl::load(garbage.path());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
}

} // namespace
