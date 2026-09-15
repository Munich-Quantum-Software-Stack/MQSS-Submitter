/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <internal/PayloadFormat.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <optional>

namespace mqss::submitter::internal {

// Cases 0-8 mirror QDMI_PROGRAM_FORMAT_T's QASM2..IQMJSON enumerators,
// stable across every supported Spec Version -- verified against every
// vendored header in tests/qdmi/MirroredConstantsSignatureCheck.cpp. Case 9
// (BATCHJOB) is genuinely version-gated (1.3.1+ only) and is instead
// verified per-version in each AdapterDescriptor_X_Y_Z.cpp.
mqss::protocol::v1::CircuitFormat circuitFormatForRawPayloadFormat(int raw) {
  switch (raw) {
  case 0:
    return mqss::protocol::v1::CIRCUIT_FORMAT_QASM2;
  case 1:
    return mqss::protocol::v1::CIRCUIT_FORMAT_QASM3;
  case 2:
    return mqss::protocol::v1::CIRCUIT_FORMAT_QIRBASESTRING;
  case 3:
    return mqss::protocol::v1::CIRCUIT_FORMAT_QIRBASEMODULE;
  case 4:
    return mqss::protocol::v1::CIRCUIT_FORMAT_QIRADAPTIVESTRING;
  case 5:
    return mqss::protocol::v1::CIRCUIT_FORMAT_QIRADAPTIVEMODULE;
  case 6:
    return mqss::protocol::v1::CIRCUIT_FORMAT_CALIBRATION;
  case 7:
    return mqss::protocol::v1::CIRCUIT_FORMAT_QPY;
  case 8:
    return mqss::protocol::v1::CIRCUIT_FORMAT_IQMJSON;
  case 9:
    return mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB;
  default:
    return mqss::protocol::v1::CIRCUIT_FORMAT_UNSPECIFIED;
  }
}

// The inverse mapping; see the verification note on
// circuitFormatForRawPayloadFormat above.
std::optional<int>
rawPayloadFormatForCircuitFormat(mqss::protocol::v1::CircuitFormat format) {
  switch (format) {
  case mqss::protocol::v1::CIRCUIT_FORMAT_QASM2:
    return 0;
  case mqss::protocol::v1::CIRCUIT_FORMAT_QASM3:
    return 1;
  case mqss::protocol::v1::CIRCUIT_FORMAT_QIRBASESTRING:
    return 2;
  case mqss::protocol::v1::CIRCUIT_FORMAT_QIRBASEMODULE:
    return 3;
  case mqss::protocol::v1::CIRCUIT_FORMAT_QIRADAPTIVESTRING:
    return 4;
  case mqss::protocol::v1::CIRCUIT_FORMAT_QIRADAPTIVEMODULE:
    return 5;
  case mqss::protocol::v1::CIRCUIT_FORMAT_CALIBRATION:
    return 6;
  case mqss::protocol::v1::CIRCUIT_FORMAT_QPY:
    return 7;
  case mqss::protocol::v1::CIRCUIT_FORMAT_IQMJSON:
    return 8;
  case mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB:
    return 9;
  default:
    return std::nullopt;
  }
}

} // namespace mqss::submitter::internal
