/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file VersionRegistry.h
/// @brief The QDMI versions this build can drive, and what each one supports.
///
/// Deliberately QDMI-free: it records facts *about* QDMI versions without
/// naming a QDMI type, so callers can reason about versions with no QDMI
/// header set on their include path. Public API, installed alongside
/// ISubmitter.h: a caller that only has an installed MQSSSubmitter package can
/// still validate a configured version against this registry before ever
/// calling createSubmitter().

#pragma once

#include <array>
#include <cstdint>
#include <mqss/submitter/ISubmitter.h>

namespace mqss::submitter {

/// @brief What one QDMI version supports, and the enum values it uses.
struct VersionTraits {
  /// @brief The version this row describes.
  AbiVersion version{};

  /// @brief Whether QDMI_PROGRAM_FORMAT_BATCHJOB exists. Added in 1.3.1.
  bool hasBatchJobFormat{};
  /// @brief Whether QDMI_DEVICE_PROPERTY_CHILDDEVICES exists. Added in 1.3.1.
  bool hasChildDevices{};
  /// @brief Whether QDMI_DEVICE_PROPERTY_QUEUELENGTH exists. Added in 1.3.3.
  bool hasQueueLength{};
  /// @brief Whether QDMI_session_retrieve_job_by_id exists. Added in 1.3.3.
  bool hasRetrieveJobById{};

  // The job-status enumerators are carried as data even though they are
  // constant across the supported range (Fact 3). They were the thing that
  // moved under the old 1.1.0 floor, and a future version could move them
  // again; a row that states the value is cheaper to re-verify than a comment
  // asserting it cannot change.

  /// @brief The value of QDMI_JOB_STATUS_DONE. 4 in every supported version.
  int jobStatusDone{};
  /// @brief The value of QDMI_JOB_STATUS_CANCELED. 5 in every supported
  ///        version.
  int jobStatusCanceled{};
  /// @brief The value of QDMI_JOB_STATUS_FAILED. 6 in every supported version.
  int jobStatusFailed{};
  /// @brief The value of QDMI_PROGRAM_FORMAT_MAX, used as the unknown-format
  ///        sentinel. 9 up to 1.3.0 and 10 from 1.3.1, so it must never be
  ///        compared across the seam. This is the one enum that still differs
  ///        across the supported range, and it is why the per-version
  ///        namespace exists (Fact 14).
  int programFormatMax{};
};

/// @brief Every QDMI version this build carries a shim for, ascending.
extern const std::array<VersionTraits, 7> kSupportedVersions;

/// @brief Look a version up in the registry.
/// @param version The exact version to find, patch included.
/// @return The traits row, or nullptr when @p version is not one of the seven
///         supported versions. There is deliberately no inference and no
///         nearest-lower fallback: a caller must not drive a driver whose ABI
///         this build has not compiled against.
[[nodiscard]] const VersionTraits *
findVersion(const AbiVersion &version) noexcept;

} // namespace mqss::submitter
