/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <algorithm>
#include <format>
#include <internal/DriverImpl.h>
#include <mqss/submitter/Client.h>

namespace mqss::submitter {

namespace {

internal::SessionParameters
toSessionParameters(const SessionConfig &sessionConfig) {
  return internal::SessionParameters{
      .token = sessionConfig.token,
      .authFile = sessionConfig.authFile,
      .authUrl = sessionConfig.authUrl,
      .username = sessionConfig.username,
      .password = sessionConfig.password,
      .projectId = sessionConfig.projectId,
  };
}

} // namespace

std::expected<Driver, Error>
Client::loadDriver(const std::filesystem::path &driverPath,
                   const SessionConfig &sessionConfig) {
  auto impl = internal::DriverImpl::load(driverPath, std::nullopt,
                                         toSessionParameters(sessionConfig));
  if (!impl) {
    return std::unexpected(impl.error());
  }
  return Driver{std::move(*impl)};
}

std::expected<Device, Error> Client::openDevice(
    const std::filesystem::path &driverPath, std::string_view deviceName,
    const SessionConfig &sessionConfig, const DeviceConfig &deviceConfig) {
  auto impl = internal::DriverImpl::load(driverPath, std::nullopt,
                                         toSessionParameters(sessionConfig));
  if (!impl) {
    return std::unexpected(impl.error());
  }

  // Prefer a uniquely named top-level Device. If there is none, a uniquely
  // named Child Device remains directly openable.
  const auto &devices = (*impl)->devices();
  const auto isTopLevelMatch =
      [deviceName](const internal::DriverDeviceRecord &record) {
        return record.name == deviceName && !record.parent.has_value();
      };
  auto matches = std::ranges::count_if(devices, isTopLevelMatch);
  auto found = std::ranges::find_if(devices, isTopLevelMatch);
  if (matches == 0) {
    matches = std::ranges::count(devices, deviceName,
                                 &internal::DriverDeviceRecord::name);
    found = std::ranges::find(devices, deviceName,
                              &internal::DriverDeviceRecord::name);
  }
  if (matches == 0) {
    return std::unexpected(Error{
        ErrorCode::NotFound, std::format("no Device named \"{}\" on Driver: {}",
                                         deviceName, driverPath.string())});
  }
  if (matches > 1) {
    return std::unexpected(
        Error{ErrorCode::InvalidArgument,
              std::format("more than one Device named \"{}\" on Driver: {}",
                          deviceName, driverPath.string())});
  }
  std::string deviceId =
      deviceConfig.deviceId.value_or(std::string(deviceName));
  return Device{std::string(deviceName), std::move(deviceId),
                static_cast<internal::RawDevice *>(found->rawDevice),
                std::move(*impl)};
}

} // namespace mqss::submitter
