/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstddef>
#include <mqss/protocol/v1/messages.pb.h>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mqss::submitter::probe {

/// @brief The Payload the probe will submit, and the format it claims.
struct SelectedPayload {
  mqss::protocol::v1::CircuitFormat format =
      mqss::protocol::v1::CIRCUIT_FORMAT_UNSPECIFIED;
  /// @brief The opaque Payload bytes. This library never interprets them and
  /// neither does the probe; they exist only to give a Device something real
  /// to run.
  std::vector<std::byte> bytes;
  /// @brief The format's short printable name, e.g. `"QASM3"`.
  std::string formatName;
};

/// @brief The short printable name of a payload format.
/// @param format The format to name.
/// @return The name with the `CIRCUIT_FORMAT_` prefix stripped.
[[nodiscard]] std::string_view
formatName(mqss::protocol::v1::CircuitFormat format);

/// @brief Picks the Payload to submit, preferring QASM3, then QASM2, then the
/// QIR formats.
/// @param supportedFormats What the Device reported via
/// `Device::supportedPayloadFormats()`.
/// @return The chosen Payload, or `std::nullopt` when the Device supports
/// none of the formats the probe ships a Payload for.
[[nodiscard]] std::optional<SelectedPayload> selectPayload(
    std::span<const mqss::protocol::v1::CircuitFormat> supportedFormats);

} // namespace mqss::submitter::probe
