/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <mqss/protocol/v1/messages.pb.h>
#include <optional>

namespace mqss::submitter::internal {

/// @brief Maps a raw `QDMI_PROGRAM_FORMAT_T` value to its `messages.proto`
/// counterpart. Not a uniform offset: `CircuitFormat` has one
/// extra enumerator (`CIRCUIT_FORMAT_QIR`) QDMI does not, so the two enums
/// diverge after QASM3. A value this build does not recognize (a newer
/// Spec Version's enumerator, or an invalid value) maps to
/// `CIRCUIT_FORMAT_UNSPECIFIED` rather than being dropped.
/// @param raw The raw `QDMI_PROGRAM_FORMAT_T` value.
/// @return The matching `CircuitFormat`, or `CIRCUIT_FORMAT_UNSPECIFIED` if
/// unrecognized.
[[nodiscard]] mqss::protocol::v1::CircuitFormat
circuitFormatForRawPayloadFormat(int raw);

/// @brief The inverse of `circuitFormatForRawPayloadFormat`, used when
/// setting a Job's Payload format (`QDMI_JOB_PARAMETER_PROGRAMFORMAT`):
/// translates this library's `CircuitFormat` back to the raw QDMI
/// enumerator to send.
/// @param format The `CircuitFormat` to translate.
/// @return The raw `QDMI_PROGRAM_FORMAT_T` value, or `std::nullopt` if
/// `format` has no QDMI counterpart (e.g. `CIRCUIT_FORMAT_UNSPECIFIED` or
/// `CIRCUIT_FORMAT_QIR`).
[[nodiscard]] std::optional<int>
rawPayloadFormatForCircuitFormat(mqss::protocol::v1::CircuitFormat format);

/// @brief Checks whether a raw QDMI program format represents text.
/// @param raw The raw `QDMI_PROGRAM_FORMAT_T` value.
/// @return True for textual formats, false otherwise.
[[nodiscard]] bool isTextualRawPayloadFormat(int raw);

} // namespace mqss::submitter::internal
