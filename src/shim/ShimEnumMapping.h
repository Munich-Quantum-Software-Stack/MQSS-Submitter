/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file ShimEnumMapping.h
/// @brief The QDMI <-> submitter enumeration translation. It lives in its own
///        header, rather than in an anonymous namespace inside QdmiShim.cpp,
///        so that it can be tested directly: a live device reports only the
///        handful of statuses and formats it happens to support, which leaves
///        most of these rows unexercised.
///
///        Internal to mqss_submitter. It names QDMI types, so nothing in
///        include/qrmci/ may include it; callers stay on ISubmitter.h.
///
///        COMPILED ONCE PER SUPPORTED QDMI VERSION, exactly like the rest of
///        src/shim/ and src/qdmi/ -- it names QDMI constants whose existence
///        and values depend on the header set. Traits and aliases below are
///        named UNQUALIFIED: this header is compiled inside
///        mqss::submitter::shim::MQSS_QDMI_NS, so a `shim::` prefix would name
///        the parent namespace and fail to compile. See the note in
///        ShimTraits.h.

#pragma once

#include "shim/ShimAbi.h"
#include "shim/ShimTraits.h"

#include <mqss/submitter/ISubmitter.h>
#include <optional>

MQSS_SHIM_NS_BEGIN

/// @brief Translate a QDMI device status into the submitter's own status.
/// @param status The QDMI status to translate.
/// @return The matching DeviceStatus, or DeviceStatus::Unknown for an
///         enumerator this build does not know.
[[nodiscard]] inline DeviceStatus
mapDeviceStatus(QDMI_Device_Status status) noexcept {
  switch (status) {
  case QDMI_DEVICE_STATUS_OFFLINE:
    return DeviceStatus::Offline;
  case QDMI_DEVICE_STATUS_IDLE:
    return DeviceStatus::Idle;
  case QDMI_DEVICE_STATUS_BUSY:
    return DeviceStatus::Busy;
  case QDMI_DEVICE_STATUS_ERROR:
    return DeviceStatus::Error;
  case QDMI_DEVICE_STATUS_MAINTENANCE:
    return DeviceStatus::Maintenance;
  case QDMI_DEVICE_STATUS_CALIBRATION:
    return DeviceStatus::Calibration;
  default:
    return DeviceStatus::Unknown;
  }
}

/// @brief Translate a QDMI program format to the seam's format enum.
/// @param format The QDMI format constant, as an int so the caller need not
///        name a version-specific enum type.
/// @return The seam's format, or CircuitFormat::Unknown for anything this
///         version does not define.
[[nodiscard]] inline CircuitFormat mapCircuitFormat(int format) noexcept {
  switch (format) {
  case QDMI_PROGRAM_FORMAT_QASM2:
    return CircuitFormat::Qasm2;
  case QDMI_PROGRAM_FORMAT_QASM3:
    return CircuitFormat::Qasm3;
  case QDMI_PROGRAM_FORMAT_QIRBASESTRING:
    return CircuitFormat::QirBaseString;
  case QDMI_PROGRAM_FORMAT_QIRBASEMODULE:
    return CircuitFormat::QirBaseModule;
  case QDMI_PROGRAM_FORMAT_QIRADAPTIVESTRING:
    return CircuitFormat::QirAdaptiveString;
  case QDMI_PROGRAM_FORMAT_QIRADAPTIVEMODULE:
    return CircuitFormat::QirAdaptiveModule;
  case QDMI_PROGRAM_FORMAT_CALIBRATION:
    return CircuitFormat::Calibration;
  default:
    break;
  }
  // QPY and IQMJSON arrived in 1.2.0, the floor, so they need no gate.
  if (format == kProgramFormatQpy) {
    return CircuitFormat::Qpy;
  }
  if (format == kProgramFormatIqmJson) {
    return CircuitFormat::IqmJson;
  }
  // BATCHJOB arrived in 1.3.1 and aliases to -1 where absent, so this
  // comparison is false rather than ill-formed on an older header set.
  if constexpr (kHasBatchJobFormat) {
    if (format == kProgramFormatBatchJob) {
      return CircuitFormat::BatchJob;
    }
  }
  return CircuitFormat::Unknown;
}

/// @brief Translate a submitter circuit format into the QDMI program format.
/// @param format The circuit format to translate.
/// @return The matching QDMI format constant, or std::nullopt for a format
///         this version cannot express. QDMI_PROGRAM_FORMAT_MAX cannot serve
///         as that sentinel here: its value is 9 up to 1.3.0 and 10 from
///         1.3.1, so it does not mean the same thing across the seam.
[[nodiscard]] inline std::optional<int>
toQdmiFormat(CircuitFormat format) noexcept {
  switch (format) {
  case CircuitFormat::Qasm2:
    return QDMI_PROGRAM_FORMAT_QASM2;
  case CircuitFormat::Qasm3:
    return QDMI_PROGRAM_FORMAT_QASM3;
  case CircuitFormat::QirBaseString:
    return QDMI_PROGRAM_FORMAT_QIRBASESTRING;
  case CircuitFormat::QirBaseModule:
    return QDMI_PROGRAM_FORMAT_QIRBASEMODULE;
  case CircuitFormat::QirAdaptiveString:
    return QDMI_PROGRAM_FORMAT_QIRADAPTIVESTRING;
  case CircuitFormat::QirAdaptiveModule:
    return QDMI_PROGRAM_FORMAT_QIRADAPTIVEMODULE;
  case CircuitFormat::Calibration:
    return QDMI_PROGRAM_FORMAT_CALIBRATION;
  case CircuitFormat::Qpy:
    return kProgramFormatQpy;
  case CircuitFormat::IqmJson:
    return kProgramFormatIqmJson;
  case CircuitFormat::BatchJob:
    if constexpr (kHasBatchJobFormat) {
      return kProgramFormatBatchJob;
    } else {
      return std::nullopt;
    }
  case CircuitFormat::Unknown:
    break;
  }
  return std::nullopt;
}

MQSS_SHIM_NS_END
