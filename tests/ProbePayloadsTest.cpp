/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <gtest/gtest.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <probe/Payloads.h>
#include <string>
#include <vector>

namespace {

using mqss::protocol::v1::CircuitFormat;
using mqss::submitter::probe::selectPayload;

std::string asText(const std::vector<std::byte> &bytes) {
  std::string text;
  for (const std::byte byte : bytes) {
    text += static_cast<char>(byte);
  }
  return text;
}

TEST(ProbePayloadsTest, PrefersQasm3WhenSeveralFormatsAreSupported) {
  const std::vector formats{CircuitFormat::CIRCUIT_FORMAT_QIR,
                            CircuitFormat::CIRCUIT_FORMAT_QASM2,
                            CircuitFormat::CIRCUIT_FORMAT_QASM3};

  const auto selected = selectPayload(formats);

  ASSERT_TRUE(selected.has_value());
  EXPECT_EQ(selected->format, CircuitFormat::CIRCUIT_FORMAT_QASM3);
  EXPECT_EQ(selected->formatName, "QASM3");
  EXPECT_NE(asText(selected->bytes).find("OPENQASM 3"), std::string::npos);
}

TEST(ProbePayloadsTest, FallsBackToQasm2WithAQasm2Payload) {
  const std::vector formats{CircuitFormat::CIRCUIT_FORMAT_QIR,
                            CircuitFormat::CIRCUIT_FORMAT_QASM2};

  const auto selected = selectPayload(formats);

  ASSERT_TRUE(selected.has_value());
  EXPECT_EQ(selected->format, CircuitFormat::CIRCUIT_FORMAT_QASM2);
  EXPECT_NE(asText(selected->bytes).find("OPENQASM 2"), std::string::npos);
}

TEST(ProbePayloadsTest, AQirOnlyDeviceGetsTheQirPayload) {
  const std::vector formats{CircuitFormat::CIRCUIT_FORMAT_QIR};

  const auto selected = selectPayload(formats);

  ASSERT_TRUE(selected.has_value());
  EXPECT_EQ(selected->format, CircuitFormat::CIRCUIT_FORMAT_QIR);
  EXPECT_NE(asText(selected->bytes).find("__quantum__qis__cnot__body"),
            std::string::npos);
}

TEST(ProbePayloadsTest, ADeviceSupportingNoKnownFormatSelectsNothing) {
  const std::vector formats{CircuitFormat::CIRCUIT_FORMAT_IQMJSON,
                            CircuitFormat::CIRCUIT_FORMAT_QPY};

  EXPECT_FALSE(selectPayload(formats).has_value());
  EXPECT_FALSE(selectPayload({}).has_value());
}

TEST(ProbePayloadsTest, EveryFormatHasAShortPrintableName) {
  EXPECT_EQ(mqss::submitter::probe::formatName(
                CircuitFormat::CIRCUIT_FORMAT_BATCHJOB),
            "BATCHJOB");
  EXPECT_EQ(mqss::submitter::probe::formatName(
                CircuitFormat::CIRCUIT_FORMAT_UNSPECIFIED),
            "UNSPECIFIED");
}

} // namespace
