/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// The Driver's config file: where it is and what it says. No QDMI types here,
// so the tests compile this file directly.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <iosfwd>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mqss::qdmi_driver {

// The device session parameters a config line may set. session_init forwards
// them in this order.
enum class DeviceParameter : std::uint8_t {
  Token,
  BaseUrl,
  Custom1,
  Custom2,
  Custom3,
  Custom4,
  Custom5,
};

// One config line: one configured device.
struct ConfiguredDevice {
  std::string library;
  std::string prefix;
  std::size_t line = 0; // 1-based line number in the config file
  std::map<DeviceParameter, std::string> parameters;
};

// A config error. `line` is 0 for an error about the whole file. `reason` is a
// fixed text that never contains any part of the file, because a line can hold
// a TOKEN.
struct ConfigError {
  std::string path;
  std::size_t line = 0;
  std::string reason;
};

struct Config {
  std::string path;
  std::vector<ConfiguredDevice> devices;
};

// `env` (the value of $QDMI_CONF) if it is set; an error if it is set but
// empty; otherwise `defaultPath`.
std::expected<std::string, ConfigError>
locateConfig(const char *env, std::string_view defaultPath);

// Parses a whole config; fails at the first bad line, or if there is no
// device line at all.
std::expected<std::vector<ConfiguredDevice>, ConfigError>
parseConfig(std::istream &input);

// Locates the config from $QDMI_CONF and `defaultPath`, then reads and parses
// it. Every error carries the path when it was located.
std::expected<Config, ConfigError> loadConfig(std::string_view defaultPath);

} // namespace mqss::qdmi_driver
