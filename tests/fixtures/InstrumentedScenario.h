/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// Shared by InstrumentedDriver.cpp (a dlopen-loaded MODULE) and the tests
// that drive it. Plain structs and namespace-scope constexpr constants only:
// an `inline` variable or function-local static in a header would become an
// STB_GNU_UNIQUE symbol in the fixture and keep it mapped after dlclose.

#include <array>
#include <cstddef>

namespace mqss::submitter::testing::fixtures {

constexpr std::size_t kInstrumentedMaxDevices = 8;
constexpr std::size_t kInstrumentedMaxChildren = 8;
constexpr std::size_t kInstrumentedTextSize = 64;
constexpr std::size_t kInstrumentedMaxCouplingEntries = 8;

/// A child-list entry that is a null handle.
constexpr int kChildNull = -1;
/// A child-list entry that is a valid-looking handle absent from DEVICES.
constexpr int kChildForeign = -2;

/// How one pool Device answers QDMI_DEVICE_PROPERTY_CHILDDEVICES.
struct InstrumentedChildList {
  /// Status of the size call; the default, QDMI_ERROR_NOTSUPPORTED, means
  /// "no children". A negative status is returned without a size.
  int firstCallStatus = -9;
  /// Status of the value call; a negative status is returned without data.
  int secondCallStatus = 0;
  /// How many of `entries` are listed.
  std::size_t count = 0;
  /// Pool indices, or kChildNull / kChildForeign.
  std::array<int, kInstrumentedMaxChildren> entries{};
  /// When non-zero, the size call reports this instead of
  /// `count * sizeof(void *)`.
  std::size_t reportedBytesOverride = 0;
  /// When non-zero, the value call reports this instead of the size call's
  /// answer.
  std::size_t secondCallBytesOverride = 0;
  /// When true, the value call leaves size_ret untouched.
  bool secondCallLeavesSizeUnset = false;
};

/// Everything a test can choose about the InstrumentedDriver's answers.
/// A value-initialized scenario gives the fixture's default behavior:
/// Spec Version 1.3.3, one Device named "Instrumented Fake Device", and no
/// children.
struct InstrumentedScenario {
  /// Reported QDMI_DEVICE_PROPERTY_LIBRARYVERSION; empty means "1.3.3".
  std::array<char, kInstrumentedTextSize> libraryVersion{};
  /// How many entries of `devices` QDMI_SESSION_PROPERTY_DEVICES lists.
  std::size_t deviceCount = 1;
  /// Pool indices listed by DEVICES, in order; repeats are allowed.
  std::array<int, kInstrumentedMaxDevices> devices{};
  /// Per pool index QDMI_DEVICE_PROPERTY_NAME; empty means
  /// "Instrumented Fake Device".
  std::array<std::array<char, kInstrumentedTextSize>, kInstrumentedMaxDevices>
      names{};
  /// Per pool index CHILDDEVICES answer.
  std::array<InstrumentedChildList, kInstrumentedMaxDevices> children{};
  /// When non-zero, DEVICES reports this byte size instead of the real one.
  std::size_t devicesByteSizeOverride = 0;
  /// When non-zero, a Job's PROGRAM size call reports this byte size.
  std::size_t programByteSizeOverride = 0;
  /// When true, QDMI_job_set_parameter refuses PROGRAMFORMAT = BATCHJOB (9)
  /// with QDMI_ERROR_NOTSUPPORTED, like a Device that takes no batch Jobs.
  bool refusesBatchJobFormat = false;
  bool acceptsEmptyProgram = false;
  int batchSubmitStatus = 0;
  /// When true, QDMI_DEVICE_PROPERTY_COUPLINGMAP lists `couplingMapLength`
  /// Site handles, each the fixture's one Site; otherwise the property is
  /// not supported.
  bool answersCouplingMap = false;
  /// How many Site handles COUPLINGMAP lists, capped at
  /// kInstrumentedMaxCouplingEntries.
  std::size_t couplingMapLength = 0;
  /// When true, QDMI_DEVICE_PROPERTY_STATUS reports `deviceStatus`, even one
  /// QDMI does not define; otherwise the property is not supported.
  bool answersDeviceStatus = false;
  int deviceStatus = 0;
  /// When true, QDMI_DEVICE_PROPERTY_PULSESUPPORT reports
  /// `pulseSupportLevel`, even one QDMI does not define; otherwise the
  /// property is not supported.
  bool answersPulseSupport = false;
  int pulseSupportLevel = 0;
};

/// The fixture's call counters. Tests read them only through
/// InstrumentedScenarioControl.h, which uses this struct itself, so no test
/// copies its layout.
struct InstrumentedCounters {
  int sessionAllocCount = 0;
  int sessionSetParameterCount = 0;
  int sessionInitCount = 0;
  int sessionFreeCount = 0;
  int driverInitCount = 0;
  int driverShutdownCount = 0;
  bool sessionWasFreedBeforeShutdown = false;
  int jobSetParameterCount = 0;
  int jobSubmitCount = 0;
  int childDevicesQueryCount = 0;
  int jobProgramQueryCount = 0;
  int deviceCreateJobCount = 0;
  int jobFreeCount = 0;
  int memberFreedBeforeBatchCount = 0;
};

} // namespace mqss::submitter::testing::fixtures
