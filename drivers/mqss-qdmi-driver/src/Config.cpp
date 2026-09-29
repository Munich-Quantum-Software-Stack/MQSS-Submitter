/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "Config.h"

#include <array>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mqss::qdmi_driver {
namespace {

// Spaces and tabs separate fields; a trailing '\r' (a CRLF file) is trailing
// whitespace.
constexpr std::string_view Whitespace = " \t\r";

constexpr std::array<std::pair<std::string_view, DeviceParameter>, 7> Keys{{
    {"TOKEN", DeviceParameter::Token},
    {"BASEURL", DeviceParameter::BaseUrl},
    {"CUSTOM1", DeviceParameter::Custom1},
    {"CUSTOM2", DeviceParameter::Custom2},
    {"CUSTOM3", DeviceParameter::Custom3},
    {"CUSTOM4", DeviceParameter::Custom4},
    {"CUSTOM5", DeviceParameter::Custom5},
}};

std::vector<std::string_view> splitFields(std::string_view line) {
  std::vector<std::string_view> fields;
  std::size_t begin = line.find_first_not_of(Whitespace);
  while (begin != std::string_view::npos) {
    const std::size_t end = line.find_first_of(Whitespace, begin);
    if (end == std::string_view::npos) {
      fields.push_back(line.substr(begin));
      break;
    }
    fields.push_back(line.substr(begin, end - begin));
    begin = line.find_first_not_of(Whitespace, end);
  }
  return fields;
}

std::optional<DeviceParameter> parameterForKey(std::string_view key) {
  for (const auto &[name, parameter] : Keys) {
    if (name == key) {
      return parameter;
    }
  }
  return std::nullopt;
}

std::unexpected<ConfigError> lineError(std::size_t line, const char *reason) {
  return std::unexpected(
      ConfigError{.path = {}, .line = line, .reason = reason});
}

} // namespace

std::expected<std::string, ConfigError>
locateConfig(const char *env, std::string_view defaultPath) {
  if (env == nullptr) {
    return std::string(defaultPath);
  }
  if (*env == '\0') {
    return lineError(0, "QDMI_CONF is set but empty");
  }
  return std::string(env);
}

std::expected<std::vector<ConfiguredDevice>, ConfigError>
parseConfig(std::istream &input) {
  std::vector<ConfiguredDevice> devices;
  std::string text;
  std::size_t line = 0;
  while (std::getline(input, text)) {
    ++line;
    const std::vector<std::string_view> fields = splitFields(text);
    if (fields.empty() || fields.front().front() == '#') {
      continue;
    }
    if (fields.size() < 2) {
      return lineError(line, "expected <library> <prefix> [KEY=value ...]");
    }
    ConfiguredDevice device{.library = std::string(fields[0]),
                            .prefix = std::string(fields[1]),
                            .line = line,
                            .parameters = {}};
    for (std::size_t i = 2; i < fields.size(); ++i) {
      const std::string_view field = fields[i];
      const std::size_t equals = field.find('=');
      if (equals == std::string_view::npos) {
        return lineError(line, "a parameter has no '='");
      }
      const auto parameter = parameterForKey(field.substr(0, equals));
      if (!parameter) {
        return lineError(line, "unknown parameter key");
      }
      if (equals + 1 == field.size()) {
        return lineError(line, "empty parameter value");
      }
      if (!device.parameters
               .emplace(*parameter, std::string(field.substr(equals + 1)))
               .second) {
        return lineError(line, "duplicate parameter key");
      }
    }
    devices.push_back(std::move(device));
  }
  if (input.bad()) {
    return lineError(line, "reading the file failed");
  }
  if (devices.empty()) {
    return lineError(0, "no device lines");
  }
  return devices;
}

std::expected<Config, ConfigError> loadConfig(std::string_view defaultPath) {
  // NOLINTNEXTLINE(concurrency-mt-unsafe) -- the Driver is single-threaded
  auto path = locateConfig(std::getenv("QDMI_CONF"), defaultPath);
  if (!path) {
    return std::unexpected(path.error());
  }
  std::ifstream file(*path);
  if (!file.is_open()) {
    return std::unexpected(ConfigError{
        .path = *path, .line = 0, .reason = "cannot open the file"});
  }
  auto devices = parseConfig(file);
  if (!devices) {
    ConfigError error = devices.error();
    error.path = *path;
    return std::unexpected(std::move(error));
  }
  return Config{.path = std::move(*path), .devices = std::move(*devices)};
}

} // namespace mqss::qdmi_driver
