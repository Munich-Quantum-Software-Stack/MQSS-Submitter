/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <gtest/gtest.h>
#include <mqss/submitter/ScaledValue.h>

namespace {

using mqss::submitter::Dimension;
using mqss::submitter::ScaledValue;

TEST(ScaledValue, RawReturnsTheUnscaledValueExactly) {
  const ScaledValue<Dimension::Length> value{500.0, 0.01, "um"};

  EXPECT_DOUBLE_EQ(value.raw(), 500.0);
}

TEST(ScaledValue, ScaledMultipliesRawByTheScaleFactor) {
  const ScaledValue<Dimension::Length> value{500.0, 0.01, "um"};

  EXPECT_DOUBLE_EQ(value.scaled(), 5.0);
}

TEST(ScaledValue, UnitReturnsTheSuppliedUnit) {
  const ScaledValue<Dimension::Duration> value{10.0, 0.001, "us"};

  EXPECT_EQ(value.unit(), "us");
}

TEST(ScaledValue, AUnitScaleFactorLeavesTheScaledValueEqualToRaw) {
  const ScaledValue<Dimension::Length> value{42.0, 1.0, "um"};

  EXPECT_DOUBLE_EQ(value.scaled(), value.raw());
}

} // namespace
