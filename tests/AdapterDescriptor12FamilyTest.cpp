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

using mqss::submitter::internal::AdapterDescriptor;
using mqss::submitter::internal::ChildDeviceHandleKind;
using mqss::submitter::internal::describeAdapter_1_2_0;
using mqss::submitter::internal::describeAdapter_1_2_1;
using mqss::submitter::internal::describeAdapter_1_2_2;
using mqss::submitter::internal::describeAdapter_1_3_0;

TEST(AdapterDescriptor12Family, EveryMemberReportsNoFeaturesAddedAfter1_2_0) {
  constexpr AdapterDescriptor expected{
      .hasQueueLength = false,
      .hasQueuePosition = false,
      .hasBatchJobs = false,
      .childDeviceHandleKind = ChildDeviceHandleKind::NotSupported,
      .hasReattachment = false,
  };

  EXPECT_EQ(describeAdapter_1_2_0(), expected);
  EXPECT_EQ(describeAdapter_1_2_1(), expected);
  EXPECT_EQ(describeAdapter_1_2_2(), expected);
  EXPECT_EQ(describeAdapter_1_3_0(), expected);
}

} // namespace
