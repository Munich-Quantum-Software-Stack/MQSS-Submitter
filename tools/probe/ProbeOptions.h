/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mqss::submitter::probe {

/// @brief The C++ type a custom Device property is read back as.
enum class CustomPropertyType { String, UInt64, Double };

/// @brief One caller-requested custom Device property.
/// `Device::customProperty` is templated on a type and indexed by a number
/// the probe cannot guess, so it is probed only when the caller names both.
struct CustomPropertyRequest {
  int index = 0;
  CustomPropertyType type = CustomPropertyType::String;
};

/// @brief Everything one probe run needs.
struct ProbeOptions {
  /// @brief The Driver library to probe.
  std::filesystem::path driverPath;
  /// @brief Restricts the probe to the one named Device instead of every
  /// Device the Driver reports. Unset probes every Device.
  std::optional<std::string> deviceName;
  /// @brief The session TOKEN every Device is opened with. Non-empty by
  /// default: some Drivers grant only READONLY access for an empty TOKEN,
  /// which would make every Job call fail with `PermissionDenied` and turn
  /// the whole Job half of the report into noise.
  std::string token = "mqss-submitter-probe";
  /// @brief The deadline handed to `Job::wait`. Zero waits indefinitely,
  /// matching `Job::wait`'s own zero-means-infinite convention.
  std::chrono::seconds timeout{5};
  /// @brief The shot count set on every submitted Job.
  std::uint64_t shotCount = 100;
  /// @brief Where to write the report; stdout when unset.
  std::optional<std::filesystem::path> outPath;
  /// @brief Custom properties to probe, in the order given.
  std::vector<CustomPropertyRequest> customProperties;
  /// @brief Set when `--help` was passed; no probe should run.
  bool helpRequested = false;
};

/// @brief Parses the command line.
/// @param args The arguments after argv[0].
/// @return The parsed options, or a human-readable message explaining what
/// was wrong with the command line.
[[nodiscard]] std::expected<ProbeOptions, std::string>
parseOptions(std::span<const std::string_view> args);

/// @brief The `--help` text, ending in a newline.
/// @return The usage text.
[[nodiscard]] std::string_view helpText();

} // namespace mqss::submitter::probe
