/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <expected>
#include <filesystem>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Driver.h>
#include <mqss/submitter/Error.h>
#include <optional>
#include <string>
#include <string_view>

namespace mqss::submitter {

/// @brief Options for `Client::loadDriver` and `Client::openDevice`,
/// controlling the QDMI session established for the Driver -- one per
/// loaded Driver, shared by every Device opened on it.
struct SessionConfig {
  /// @brief The QDMI session's TOKEN parameter. Defaults to an
  /// empty string when absent, since some Drivers refuse to initialize
  /// without one having been set. Never logged, placed in an `Error`, or
  /// echoed back through any accessor.
  std::optional<std::string> token;
  /// @brief The QDMI session's AUTHFILE parameter: a file path to
  /// authentication information. Unset unless the caller supplies one.
  std::optional<std::string> authFile;
  /// @brief The QDMI session's AUTHURL parameter: the URL of an
  /// authentication server. Unset unless the caller supplies one.
  std::optional<std::string> authUrl;
  /// @brief The QDMI session's USERNAME parameter. Unset unless
  /// the caller supplies one.
  std::optional<std::string> username;
  /// @brief The QDMI session's PASSWORD parameter. Never logged,
  /// placed in an `Error`, or echoed back through any accessor.
  /// Unset unless the caller supplies one.
  std::optional<std::string> password;
  /// @brief The QDMI session's PROJECTID parameter. Unset unless
  /// the caller supplies one.
  std::optional<std::string> projectId;
};

/// @brief Options for `Client::openDevice`, controlling the opened Device
/// itself rather than the Driver session it is opened through.
struct DeviceConfig {
  /// @brief The caller-supplied Device ID. Defaults to the opened Device's
  /// name when absent; the library never generates one.
  std::optional<std::string> deviceId;
};

/// @brief The library's single entry point: the caller always names the
/// Driver and Device it wants.
class Client {
public:
  Client() = default;
  Client(const Client &) = delete;
  Client &operator=(const Client &) = delete;
  Client(Client &&) noexcept = default;
  Client &operator=(Client &&) noexcept = default;
  ~Client() = default;

  /// @brief Loads the Driver at an explicit path. The Driver loads its own
  /// Devices; call `Driver::devices()` to enumerate them.
  ///
  /// A second call with the same canonical `driverPath` as an
  /// already-loaded Driver returns that existing Driver instead of
  /// initializing a new QDMI session. `sessionConfig` supplied on that
  /// second call is **not applied** -- credentials included -- since the
  /// session the first call already established is not re-parameterized.
  /// @param driverPath Filesystem path to the Driver library.
  /// @param sessionConfig Caller-supplied session configuration.
  /// @return The loaded Driver, or the `Error` explaining why it could not
  /// be loaded.
  [[nodiscard]] std::expected<Driver, Error>
  loadDriver(const std::filesystem::path &driverPath,
             const SessionConfig &sessionConfig);

  /// @brief Loads the Driver at `driverPath` and opens the Device
  /// it reports named `deviceName`, preferring a uniquely matching top-level
  /// Device. When no top-level Device has that name, a uniquely matching Child
  /// Device may be opened. Fails with `ErrorCode::NotFound` if no applicable
  /// Device has that name and `ErrorCode::InvalidArgument` if the matching
  /// top-level Devices, or Child Devices when no top-level Device matches, are
  /// ambiguous. Such Devices stay reachable through `Driver::devices()` and
  /// `Device::children()`.
  /// @param driverPath Filesystem path to the Driver library.
  /// @param deviceName The Driver-reported Device name to open.
  /// @param sessionConfig Caller-supplied session configuration -- ignored,
  /// credentials included, when an already-loaded Driver at this canonical
  /// path is reused, the same as `loadDriver`.
  /// @param deviceConfig Caller-supplied Device configuration; its Device
  /// ID applies to a Child Device too.
  /// @return The opened Device, or the `Error` explaining why it could not
  /// be opened.
  [[nodiscard]] std::expected<Device, Error>
  openDevice(const std::filesystem::path &driverPath,
             std::string_view deviceName, const SessionConfig &sessionConfig,
             const DeviceConfig &deviceConfig);
};

} // namespace mqss::submitter
