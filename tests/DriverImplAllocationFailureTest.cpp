/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// DriverImpl::load when the allocation right after the DriverImpl itself
// fails -- the shared_ptr control block. The load must clean up exactly once:
// std::bad_alloc is the one exception the library lets through, and it must
// not leave the load's cleanup to run a second time.
//
// This file replaces the global operator new for the whole test executable.
// It forwards to malloc unless a test arms it, on this thread only.

#include "fixtures/InstrumentedScenarioControl.h"

#include <cstddef>
#include <cstdlib>
#include <dlfcn.h>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <internal/DriverImpl.h>
#include <new>

namespace {

// Once an allocation of `failAfterSize` bytes happens, the next one throws.
thread_local std::size_t failAfterSize = 0;
thread_local bool failNext = false;

} // namespace

// NOLINTBEGIN(cppcoreguidelines-no-malloc,misc-new-delete-overloads)
void *operator new(std::size_t size) {
  if (failNext) {
    failNext = false;
    failAfterSize = 0;
    throw std::bad_alloc();
  }
  if (failAfterSize != 0 && size == failAfterSize) {
    failNext = true;
  }
  if (void *memory = std::malloc(size == 0 ? 1 : size)) {
    return memory;
  }
  throw std::bad_alloc();
}
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t /*size*/) noexcept {
  std::free(memory);
}
// NOLINTEND(cppcoreguidelines-no-malloc,misc-new-delete-overloads)

namespace {

using mqss::submitter::internal::DriverImpl;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::liveInstrumentedCounters;

TEST(DriverImplAllocationFailure, AFailedControlBlockCleansUpExactlyOnce) {
  // Keeps the library mapped, and its counters readable, after the load's
  // own dlclose.
  void *keepMapped =
      dlopen(kInstrumentedDriverPath, RTLD_NOW | RTLD_LOCAL); // NOLINT
  ASSERT_NE(keepMapped, nullptr);
  const auto *counters = liveInstrumentedCounters(keepMapped);
  ASSERT_NE(counters, nullptr);
  const int sessionFreesBefore = counters->sessionFreeCount;
  const int shutdownsBefore = counters->driverShutdownCount;

  failAfterSize = sizeof(DriverImpl);
  EXPECT_THROW((void)DriverImpl::load(kInstrumentedDriverPath), std::bad_alloc);
  const bool armed = failAfterSize != 0;
  failAfterSize = 0;
  failNext = false;

  EXPECT_FALSE(armed) << "no allocation failed; the test did not run";
  EXPECT_EQ(counters->sessionFreeCount - sessionFreesBefore, 1);
  EXPECT_EQ(counters->driverShutdownCount - shutdownsBefore, 1);
  EXPECT_TRUE(counters->sessionWasFreedBeforeShutdown);

  dlclose(keepMapped);
}

} // namespace
