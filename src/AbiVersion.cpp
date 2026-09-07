/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file AbiVersion.cpp
/// @brief The compiled-in QDMI client version, the parser for the version a
///        deployment declares for its driver, and the error-kind names.

#include <charconv>
#include <cstdint>
#include <expected>
#include <mqss/submitter/ISubmitter.h>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

std::string_view mqss::submitter::toString(Error::Kind kind) noexcept {
  switch (kind) {
  case Error::Kind::DriverNotFound:
    return "DriverNotFound";
  case Error::Kind::AbiMismatch:
    return "AbiMismatch";
  case Error::Kind::DeviceNotFound:
    return "DeviceNotFound";
  case Error::Kind::SubmissionFailed:
    return "SubmissionFailed";
  case Error::Kind::DeviceError:
    return "DeviceError";
  case Error::Kind::InvalidArgument:
    return "InvalidArgument";
  case Error::Kind::Internal:
    return "Internal";
  }
  return "Unknown";
}

std::string mqss::submitter::toString(const AbiVersion &version) {
  return std::to_string(version.major) + "." + std::to_string(version.minor) +
         "." + std::to_string(version.patch);
}

mqss::submitter::AbiVersion mqss::submitter::clientAbiVersion() noexcept {
  return AbiVersion{MQSS_SUBMITTER_QDMI_VERSION_MAJOR,
                    MQSS_SUBMITTER_QDMI_VERSION_MINOR,
                    MQSS_SUBMITTER_QDMI_VERSION_PATCH};
}

namespace {

/// @brief Parse one dot-separated component as a run of decimal digits.
/// @param text The component to parse.
/// @return The value, or nullopt if @p text is empty or holds anything but
///         decimal digits -- a leading sign included, which from_chars would
///         otherwise accept for a signed type.
std::optional<std::uint32_t> parseComponent(std::string_view text) {
  if (text.empty()) {
    return std::nullopt;
  }
  for (const char character : text) {
    if (character < '0' || character > '9') {
      return std::nullopt;
    }
  }
  std::uint32_t value{};
  const auto *const end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  if (result.ec != std::errc{} || result.ptr != end) {
    return std::nullopt;
  }
  return value;
}

} // namespace

std::expected<mqss::submitter::AbiVersion, mqss::submitter::Error>
mqss::submitter::parseAbiVersion(std::string_view text) {
  const auto malformed = [text] {
    return std::unexpected(
        Error{Error::Kind::InvalidArgument,
              "Malformed QDMI version '" + std::string(text) +
                  "': expected major.minor or major.minor.patch"});
  };

  std::vector<std::string_view> components;
  std::size_t start = 0;
  while (true) {
    const auto dot = text.find('.', start);
    if (dot == std::string_view::npos) {
      components.push_back(text.substr(start));
      break;
    }
    components.push_back(text.substr(start, dot - start));
    start = dot + 1;
    // A fourth component is already one too many; stop rather than grow.
    if (components.size() > 3) {
      return malformed();
    }
  }

  if (components.size() != 2 && components.size() != 3) {
    return malformed();
  }

  const auto major = parseComponent(components[0]);
  const auto minor = parseComponent(components[1]);
  if (!major || !minor) {
    return malformed();
  }
  std::uint32_t patch = 0;
  if (components.size() == 3) {
    const auto parsed = parseComponent(components[2]);
    if (!parsed) {
      return malformed();
    }
    patch = *parsed;
  }

  return AbiVersion{*major, *minor, patch};
}
