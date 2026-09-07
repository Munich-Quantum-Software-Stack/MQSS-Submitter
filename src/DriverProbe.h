/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file DriverProbe.h
/// @brief Reads what QDMI version a driver library implements, by symbol
///        presence only -- no supported version can be asked directly.
///
/// QDMI-free: this dlopen()s a library and dlsym()s symbol names as strings.
/// It includes no QDMI header, so it belongs to no shim and needs no version.

#pragma once

#include <expected>
#include <mqss/submitter/ISubmitter.h>
#include <string_view>

namespace mqss::submitter {

/// @brief What a driver's symbols reveal about its QDMI version.
///
/// A range, not a version. For any supported driver no probe can recover a
/// patch level, and across 1.2.0-1.3.2 the exported client function set is
/// identical, so not even a minor is recoverable. The probe narrows; the
/// deployment's declared version chooses within what it allows.
struct ProbeResult {
  /// @brief The lowest version consistent with the symbols found.
  AbiVersion lowest{};
  /// @brief The highest version consistent with the symbols found.
  AbiVersion highest{};
  /// @brief True when the driver reported its own version directly, making
  ///        lowest == highest an answer rather than a bound. Always false in
  ///        this build: the one entry point that could answer directly,
  ///        QDMI_driver_get_client_abi_version, existed only at the
  ///        now-out-of-scope QDMI 1.4.0 (Fact 8, Revision 5). The field
  ///        stays so a future version that adds such a query does not need a
  ///        signature change here.
  bool exact{};

  /// @brief Whether a declared version is consistent with this probe.
  /// @param version The version the deployment declared.
  /// @return True when @p version lies within [lowest, highest].
  [[nodiscard]] bool admits(const AbiVersion &version) const noexcept;
};

/// @brief Probe a driver library for its QDMI version.
/// @param driverName The driver to load, resolved by resolveDriverLibrary()
///        so the probe and the loader always agree on the file.
/// @return What the symbols reveal, or DriverNotFound if the library would not
///         load.
[[nodiscard]] std::expected<ProbeResult, Error>
probeDriver(std::string_view driverName);

} // namespace mqss::submitter
