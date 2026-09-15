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
using mqss::submitter::internal::describeAdapter_1_3_2;

TEST(AdapterDescriptor_1_3_2, ReportsSessionParameterOnlyChildHandles) {
  const auto descriptor = describeAdapter_1_3_2();

  EXPECT_TRUE(descriptor.hasBatchJobs);
  EXPECT_EQ(descriptor.programFormatBatchJob, 9);
  EXPECT_EQ(descriptor.childDeviceHandleKind,
            ChildDeviceHandleKind::SessionParameterOnly);
  EXPECT_FALSE(descriptor.hasReattachment);
}

} // namespace
