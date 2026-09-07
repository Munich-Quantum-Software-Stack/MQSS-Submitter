/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file ShimVtable.h
/// @brief The QDMI-free boundary between the version shims and everything
///        above them.
///
/// Seven translation units compile against seven QDMI header sets, each
/// defining same-named enum types with different enumerator values. Letting any
/// of those types reach a shared header would be a one-definition-rule
/// violation that the compiler cannot diagnose and the linker resolves
/// arbitrarily. So nothing QDMI-typed appears here: handles cross as void*, and
/// statuses and formats cross already normalised.

#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <mqss/submitter/ISubmitter.h>
#include <string>
#include <string_view>
#include <vector>

namespace mqss::submitter {

/// @brief An opaque handle to shim-owned state. Only the shim that produced
///        one may interpret it.
using ShimHandle = void *;

/// @brief One QDMI client generation, reduced to the operations ISubmitter
///        needs.
///
/// Thick by design. The variation between versions is enum values
/// (QDMI_PROGRAM_FORMAT_MAX) and symbol presence
/// (QDMI_session_retrieve_job_by_id, absent before 1.3.3). A thin table
/// mirroring QDMI's 19 functions would push both of those differences upward as
/// a conditional, which is precisely what this boundary exists to prevent.
///
/// Every function pointer below default-initializes to nullptr. That is not
/// just convenience: Task 6's QdmiShim.cpp builds kVtable with a designated
/// initializer that sets only .version, deliberately leaving every function
/// pointer for Task 7 to fill in later. Without a default member initializer
/// here, that aggregate-init pattern trips -Wmissing-field-initializers
/// (part of -Wextra) once per field, per instantiation -- noisy, and no
/// diagnostic anyone should act on, since leaving a not-yet-implemented
/// pointer null is exactly the intended state. A default member initializer
/// makes "unset" and "not yet implemented" the same, correct value instead of
/// suppressing the warning.
struct ShimVtable {
  /// @brief The version this shim was compiled against.
  AbiVersion version{};

  /// @brief Open a driver library and a device on it.
  /// @param driverName The driver library to load.
  /// @param deviceName The device to open, or empty for the first available.
  /// @param token The client authentication token.
  /// @return A session handle owning the driver and device, or an error.
  std::expected<ShimHandle, Error> (*openSession)(
      std::string_view driverName, std::string_view deviceName,
      std::string_view token) = nullptr;

  /// @brief Close a session and release its driver library.
  /// @param session A handle from openSession(). Ignored when null.
  void (*closeSession)(ShimHandle session) = nullptr;

  /// @brief Submit circuits as one logical job.
  /// @param session A handle from openSession().
  /// @param programs The circuit payloads, one per circuit.
  /// @param shots Shots to run for each circuit.
  /// @param format The already-validated format to submit in.
  /// @return A job handle, or an error.
  std::expected<ShimHandle, Error> (*submitJob)(
      ShimHandle session, const std::vector<std::string> &programs,
      std::size_t shots, CircuitFormat format) = nullptr;

  /// @brief Wait for a job and collect one histogram entry per circuit.
  /// @param session A handle from openSession().
  /// @param job A handle from submitJob(). Released on success.
  /// @return The per-circuit histograms, or an error.
  std::expected<Histogram, Error> (*collectJob)(ShimHandle session,
                                                ShimHandle job) = nullptr;

  /// @brief Release a job without collecting it.
  /// @param job A handle from submitJob(). Ignored when null.
  void (*releaseJob)(ShimHandle job) = nullptr;

  /// @brief Read the device's identifier.
  std::expected<std::string, Error> (*deviceId)(ShimHandle session) = nullptr;
  /// @brief Read the device's qubit count.
  std::expected<std::size_t, Error> (*deviceNumQubits)(ShimHandle session) =
      nullptr;
  /// @brief Read the device's status, already normalised.
  std::expected<DeviceStatus, Error> (*deviceStatus)(ShimHandle session) =
      nullptr;
  /// @brief Read the device's supported instruction names.
  std::expected<std::vector<std::string>, Error> (*deviceInstructions)(
      ShimHandle session) = nullptr;
  /// @brief Read the device's coupling map as qubit index pairs.
  std::expected<std::vector<std::pair<std::size_t, std::size_t>>, Error> (
      *deviceConnectivity)(ShimHandle session) = nullptr;
  /// @brief Read the formats the device accepts, already normalised.
  std::expected<std::vector<CircuitFormat>, Error> (*deviceSupportedFormats)(
      ShimHandle session) = nullptr;

  /// @brief Whether this shim can represent @p format at all. Used to gate
  ///        emission: a 1.2 shim must never be handed BatchJob.
  bool (*supportsFormat)(CircuitFormat format) = nullptr;
};

/// @brief Find the shim compiled against an exact QDMI version.
/// @param version The version to find, patch included.
/// @return The shim's table, or nullptr when no shim was compiled for
///         @p version. A caller must treat nullptr as a hard startup failure,
///         never as a reason to fall back to a neighbouring version.
[[nodiscard]] const ShimVtable *shimForVersion(const AbiVersion &version);

} // namespace mqss::submitter
