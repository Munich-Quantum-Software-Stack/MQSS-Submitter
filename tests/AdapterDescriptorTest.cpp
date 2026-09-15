/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <gtest/gtest.h>
#include <internal/AdapterDescriptor.h>

namespace {

using mqss::submitter::internal::AdapterDescriptor;
using mqss::submitter::internal::ChildDeviceHandleKind;

TEST(AdapterDescriptor, DefaultConstructedReportsNoOptionalFeatures) {
  constexpr AdapterDescriptor descriptor{};

  EXPECT_FALSE(descriptor.hasQueueLength);
  EXPECT_FALSE(descriptor.hasQueuePosition);
  EXPECT_FALSE(descriptor.hasBatchJobs);
  EXPECT_FALSE(descriptor.hasReattachment);
  EXPECT_EQ(descriptor.childDeviceHandleKind,
            ChildDeviceHandleKind::NotSupported);
}

TEST(AdapterDescriptor, EqualityComparesEveryField) {
  constexpr AdapterDescriptor base{.hasQueueLength = true,
                                   .devicePropertyQueueLength = 17};
  constexpr AdapterDescriptor same{.hasQueueLength = true,
                                   .devicePropertyQueueLength = 17};
  constexpr AdapterDescriptor different{.hasQueueLength = true,
                                        .devicePropertyQueueLength = 99};

  EXPECT_EQ(base, same);
  EXPECT_NE(base, different);
}

} // namespace
