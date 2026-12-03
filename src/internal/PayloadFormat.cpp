/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <algorithm>
#include <array>
#include <internal/PayloadFormat.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <optional>

namespace mqss::submitter::internal {
namespace {

using mqss::protocol::v1::CircuitFormat;

// One QDMI_PROGRAM_FORMAT_T value and the CircuitFormat it maps to.
struct RawFormatMapping {
  int raw = 0;
  CircuitFormat format = CircuitFormat::CIRCUIT_FORMAT_UNSPECIFIED;
  bool textual = false;
};

// QASM2..IQMJSON (0-8) are stable across every supported Spec Version --
// verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp. BATCHJOB (9) exists from
// 1.3.1 and is verified per-version in each AdapterDescriptor_X_Y_Z.cpp. Each
// raw value is spelled out, not implied by position, and both conversion
// directions use this one table. BATCHJOB only ever travels Driver -> caller
// (Job::payloadFormat, Device::supportedPayloadFormats): Job::setPayload
// refuses it, and Device::createBatchJob sets the raw value from the
// descriptor's programFormatBatchJob instead.
constexpr auto RawFormatMappings = std::to_array<RawFormatMapping>({
    {.raw = 0, .format = CircuitFormat::CIRCUIT_FORMAT_QASM2, .textual = true},
    {.raw = 1, .format = CircuitFormat::CIRCUIT_FORMAT_QASM3, .textual = true},
    {.raw = 2,
     .format = CircuitFormat::CIRCUIT_FORMAT_QIRBASESTRING,
     .textual = true},
    {.raw = 3, .format = CircuitFormat::CIRCUIT_FORMAT_QIRBASEMODULE},
    {.raw = 4,
     .format = CircuitFormat::CIRCUIT_FORMAT_QIRADAPTIVESTRING,
     .textual = true},
    {.raw = 5, .format = CircuitFormat::CIRCUIT_FORMAT_QIRADAPTIVEMODULE},
    {.raw = 6, .format = CircuitFormat::CIRCUIT_FORMAT_CALIBRATION},
    {.raw = 7, .format = CircuitFormat::CIRCUIT_FORMAT_QPY},
    {.raw = 8,
     .format = CircuitFormat::CIRCUIT_FORMAT_IQMJSON,
     .textual = true},
    {.raw = 9, .format = CircuitFormat::CIRCUIT_FORMAT_BATCHJOB},
});

} // namespace

CircuitFormat circuitFormatForRawPayloadFormat(int raw) {
  const auto *found =
      std::ranges::find(RawFormatMappings, raw, &RawFormatMapping::raw);
  return found == RawFormatMappings.end()
             ? CircuitFormat::CIRCUIT_FORMAT_UNSPECIFIED
             : found->format;
}

std::optional<int> rawPayloadFormatForCircuitFormat(CircuitFormat format) {
  const auto *found =
      std::ranges::find(RawFormatMappings, format, &RawFormatMapping::format);
  if (found == RawFormatMappings.end()) {
    return std::nullopt;
  }
  return found->raw;
}

bool isTextualRawPayloadFormat(int raw) {
  const auto *found =
      std::ranges::find(RawFormatMappings, raw, &RawFormatMapping::raw);
  return found != RawFormatMappings.end() && found->textual;
}

} // namespace mqss::submitter::internal
