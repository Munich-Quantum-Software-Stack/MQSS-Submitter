/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <gtest/gtest.h>
#include <internal/AdapterDescriptor.h>
#include <internal/adapters/AdapterFactories.h>

namespace {

using mqss::submitter::internal::ChildDeviceHandleKind;
using mqss::submitter::internal::describeAdapter_1_3_3;

TEST(AdapterDescriptor_1_3_3, ReportsEveryFeatureAdded1_3_3AndLater) {
  const auto descriptor = describeAdapter_1_3_3();

  EXPECT_TRUE(descriptor.hasQueueLength);
  EXPECT_EQ(descriptor.devicePropertyQueueLength, 17);
  EXPECT_TRUE(descriptor.hasQueuePosition);
  EXPECT_EQ(descriptor.jobPropertyQueuePosition, 4);
  EXPECT_TRUE(descriptor.hasBatchJobs);
  EXPECT_EQ(descriptor.programFormatBatchJob, 9);
  EXPECT_EQ(descriptor.childDeviceHandleKind,
            ChildDeviceHandleKind::SessionParameterOnly);
  EXPECT_TRUE(descriptor.hasReattachment);
}

} // namespace
