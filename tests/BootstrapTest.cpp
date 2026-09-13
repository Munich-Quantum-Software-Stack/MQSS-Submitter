/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <gtest/gtest.h>
#include <mqss/Protocol.hpp>

TEST(Bootstrap, BuildsAndRuns) { ASSERT_TRUE(true); }

TEST(Bootstrap, CircuitFormatIsConstructibleAndPrintable) {
  const mqss::CircuitFormat format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2;

  EXPECT_EQ(mqss::protocol::v1::CircuitFormat_Name(format),
            "CIRCUIT_FORMAT_QASM2");
}
