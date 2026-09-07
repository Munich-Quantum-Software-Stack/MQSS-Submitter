/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file TestQdmiEnumMapping.cpp
/// @brief Covers the QDMI <-> submitter enumeration translation that sits
///        below the ISubmitter seam. The suites that used to pin the QDMI
///        constants directly lived in TestConstantsMapping.cpp until the maps
///        moved under the seam; a live device reports only a handful of
///        statuses and formats, so without this file most rows of these tables
///        are never executed and a swapped pair would go unnoticed.
///
///        ShimEnumMapping.h is a per-version header now, so this target picks
///        one ABI to compile against -- the primary, set by
///        tests/unit/CMakeLists.txt via MQSS_QDMI_NS and
///        QDMI_SHIM_VERSION_{MAJOR,MINOR,PATCH}. The names it declares live in
///        mqss::submitter::shim::MQSS_QDMI_NS; the `using namespace` below
///        brings them into scope for this file the same way a caller inside
///        that namespace would see them unqualified.

#include "shim/ShimEnumMapping.h"

#include <gtest/gtest.h>
#include <optional>

namespace mqss::submitter::test {

using namespace mqss::submitter::shim::MQSS_QDMI_NS; // NOLINT

// ===========================================================================
// mapDeviceStatus
// ===========================================================================
TEST(QdmiMapDeviceStatusTest, TranslatesEveryKnownStatus) {
  EXPECT_EQ(mapDeviceStatus(QDMI_DEVICE_STATUS_OFFLINE), DeviceStatus::Offline);
  EXPECT_EQ(mapDeviceStatus(QDMI_DEVICE_STATUS_IDLE), DeviceStatus::Idle);
  EXPECT_EQ(mapDeviceStatus(QDMI_DEVICE_STATUS_BUSY), DeviceStatus::Busy);
  EXPECT_EQ(mapDeviceStatus(QDMI_DEVICE_STATUS_ERROR), DeviceStatus::Error);
  EXPECT_EQ(mapDeviceStatus(QDMI_DEVICE_STATUS_MAINTENANCE),
            DeviceStatus::Maintenance);
  EXPECT_EQ(mapDeviceStatus(QDMI_DEVICE_STATUS_CALIBRATION),
            DeviceStatus::Calibration);
}

TEST(QdmiMapDeviceStatusTest, UnknownEnumeratorBecomesUnknown) {
  // QDMI_DEVICE_STATUS_MAX is a real enum value with no mapping case; a status
  // this build does not know must never be reported as a usable one.
  EXPECT_EQ(mapDeviceStatus(QDMI_DEVICE_STATUS_MAX), DeviceStatus::Unknown);
}

// ===========================================================================
// mapCircuitFormat
// ===========================================================================
TEST(QdmiMapCircuitFormatTest, TranslatesEveryKnownFormat) {
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_QASM2), CircuitFormat::Qasm2);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_QASM3), CircuitFormat::Qasm3);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_QIRBASESTRING),
            CircuitFormat::QirBaseString);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_QIRBASEMODULE),
            CircuitFormat::QirBaseModule);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_QIRADAPTIVESTRING),
            CircuitFormat::QirAdaptiveString);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_QIRADAPTIVEMODULE),
            CircuitFormat::QirAdaptiveModule);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_CALIBRATION),
            CircuitFormat::Calibration);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_QPY), CircuitFormat::Qpy);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_IQMJSON),
            CircuitFormat::IqmJson);
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_BATCHJOB),
            CircuitFormat::BatchJob);
}

TEST(QdmiMapCircuitFormatTest, UnknownEnumeratorBecomesUnknown) {
  EXPECT_EQ(mapCircuitFormat(QDMI_PROGRAM_FORMAT_MAX), CircuitFormat::Unknown);
}

// ===========================================================================
// toQdmiFormat
// ===========================================================================
TEST(QdmiToQdmiFormatTest, TranslatesEveryKnownFormat) {
  EXPECT_EQ(toQdmiFormat(CircuitFormat::Qasm2), QDMI_PROGRAM_FORMAT_QASM2);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::Qasm3), QDMI_PROGRAM_FORMAT_QASM3);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::QirBaseString),
            QDMI_PROGRAM_FORMAT_QIRBASESTRING);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::QirBaseModule),
            QDMI_PROGRAM_FORMAT_QIRBASEMODULE);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::QirAdaptiveString),
            QDMI_PROGRAM_FORMAT_QIRADAPTIVESTRING);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::QirAdaptiveModule),
            QDMI_PROGRAM_FORMAT_QIRADAPTIVEMODULE);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::Calibration),
            QDMI_PROGRAM_FORMAT_CALIBRATION);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::Qpy), QDMI_PROGRAM_FORMAT_QPY);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::IqmJson), QDMI_PROGRAM_FORMAT_IQMJSON);
  EXPECT_EQ(toQdmiFormat(CircuitFormat::BatchJob),
            QDMI_PROGRAM_FORMAT_BATCHJOB);
}

TEST(QdmiToQdmiFormatTest, UnknownHasNoQdmiEnumerator) {
  // std::nullopt, not QDMI_PROGRAM_FORMAT_MAX: that sentinel's value differs
  // across the supported range (9 up to 1.3.0, 10 from 1.3.1), so it cannot
  // mean "unknown" across the seam. QdmiShim.cpp's submitJob refuses a job on
  // exactly this value.
  EXPECT_EQ(toQdmiFormat(CircuitFormat::Unknown), std::nullopt);
}

// ===========================================================================
// Round trip
// ===========================================================================
TEST(QdmiEnumMappingRoundTripTest, EveryKnownFormatSurvivesBothDirections) {
  // The two tables are written out separately, so a row edited in one and not
  // the other is exactly the mistake this catches.
  for (const auto format :
       {CircuitFormat::Qasm2, CircuitFormat::Qasm3,
        CircuitFormat::QirBaseString, CircuitFormat::QirBaseModule,
        CircuitFormat::QirAdaptiveString, CircuitFormat::QirAdaptiveModule,
        CircuitFormat::Calibration, CircuitFormat::Qpy, CircuitFormat::IqmJson,
        CircuitFormat::BatchJob}) {
    const auto qdmiFormat = toQdmiFormat(format);
    ASSERT_TRUE(qdmiFormat.has_value());
    EXPECT_EQ(mapCircuitFormat(*qdmiFormat), format);
  }
}

} // namespace mqss::submitter::test
