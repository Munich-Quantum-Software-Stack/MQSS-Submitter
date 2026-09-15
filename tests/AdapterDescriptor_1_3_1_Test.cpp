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
using mqss::submitter::internal::describeAdapter_1_3_1;

TEST(AdapterDescriptor_1_3_1, ReportsBatchJobsAndFullDeviceChildHandlesOnly) {
  const auto descriptor = describeAdapter_1_3_1();

  EXPECT_FALSE(descriptor.hasQueueLength);
  EXPECT_FALSE(descriptor.hasQueuePosition);
  EXPECT_TRUE(descriptor.hasBatchJobs);
  EXPECT_EQ(descriptor.programFormatBatchJob, 9);
  EXPECT_EQ(descriptor.childDeviceHandleKind,
            ChildDeviceHandleKind::FullDevice);
  EXPECT_FALSE(descriptor.hasReattachment);
}

} // namespace
