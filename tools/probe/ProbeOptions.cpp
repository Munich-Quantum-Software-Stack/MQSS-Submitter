/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "probe/ProbeOptions.h"

#include <charconv>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace mqss::submitter::probe {
namespace {

std::unexpected<std::string> fail(std::string message) {
  return std::unexpected(std::move(message));
}

template <typename T> bool parseNumber(std::string_view text, T &out) {
  if (text.empty()) {
    return false;
  }
  const auto *const begin = text.data();
  const auto *const end = begin + text.size();
  const auto result = std::from_chars(begin, end, out);
  return result.ec == std::errc{} && result.ptr == end;
}

std::expected<CustomPropertyRequest, std::string>
parseCustomProperty(std::string_view value) {
  const auto separator = value.find(':');
  if (separator == std::string_view::npos) {
    return fail("--custom-property expects N:type, got: " + std::string(value));
  }
  CustomPropertyRequest request;
  if (!parseNumber(value.substr(0, separator), request.index)) {
    return fail("--custom-property index is not a number: " +
                std::string(value));
  }
  const std::string_view type = value.substr(separator + 1);
  if (type == "string") {
    request.type = CustomPropertyType::String;
  } else if (type == "uint64") {
    request.type = CustomPropertyType::UInt64;
  } else if (type == "double") {
    request.type = CustomPropertyType::Double;
  } else {
    return fail("--custom-property type must be string, uint64 or double, "
                "got: " +
                std::string(value));
  }
  return request;
}

} // namespace

std::string_view helpText() {
  return R"(Usage: mqss-submitter-probe [options] <driver.so>

Loads the Driver at <driver.so>, walks every Device it reports and every call
on the mqss::submitter public interface, and writes a Markdown report saying
which calls are supported, which are unsupported on this Driver's QDMI Spec
Version, and which failed. It always exits 0 on a completed run: unsupported
and failing calls are the report's content, not an error.

The probe submits real Jobs, including one it immediately cancels.

Options:
  --token <string>          Session TOKEN every Device is opened with.
                            Default: mqss-submitter-probe. Some Drivers grant
                            only READONLY access for an empty TOKEN.
  --device <name>           Probe only the named Device instead of every
                            Device the Driver reports.
  --timeout-s <number>      Deadline handed to Job::wait, in seconds. 0 waits
                            indefinitely. Default: 5.
  --shots <number>          Shot count set on every submitted Job. Default: 100.
  --custom-property N:type  Probe Device::customProperty<type>(N). Repeatable.
                            type is one of string, uint64, double. Without this
                            flag the call is reported as skipped, since the
                            probe cannot guess a Driver's property indices.
  --out <path>              Write the report to <path> instead of stdout.
  --help                    Print this text and exit.

Drivers that read their Device configuration from $QDMI_CONF need that set in
the environment before the probe runs.
)";
}

std::expected<ProbeOptions, std::string>
parseOptions(std::span<const std::string_view> args) {
  ProbeOptions options;
  bool driverPathSeen = false;

  for (std::size_t index = 0; index < args.size(); ++index) {
    const std::string_view argument = args[index];

    if (argument == "--help" || argument == "-h") {
      options.helpRequested = true;
      return options;
    }

    if (argument.starts_with("--")) {
      if (index + 1 >= args.size()) {
        return fail(std::string(argument) + " expects a value");
      }
      const std::string_view value = args[++index];

      if (argument == "--token") {
        options.token = std::string(value);
      } else if (argument == "--device") {
        options.deviceName = std::string(value);
      } else if (argument == "--out") {
        options.outPath = std::filesystem::path(value);
      } else if (argument == "--timeout-s") {
        std::int64_t seconds = 0;
        if (!parseNumber(value, seconds) || seconds < 0) {
          return fail("--timeout-s is not a non-negative number: " +
                      std::string(value));
        }
        options.timeout = std::chrono::seconds{seconds};
      } else if (argument == "--shots") {
        if (!parseNumber(value, options.shotCount)) {
          return fail("--shots is not a number: " + std::string(value));
        }
      } else if (argument == "--custom-property") {
        const auto request = parseCustomProperty(value);
        if (!request.has_value()) {
          return std::unexpected(request.error());
        }
        options.customProperties.push_back(*request);
      } else {
        return fail("unknown option: " + std::string(argument));
      }
      continue;
    }

    if (driverPathSeen) {
      return fail("exactly one Driver path is expected, got a second: " +
                  std::string(argument));
    }
    options.driverPath = std::filesystem::path(argument);
    driverPathSeen = true;
  }

  if (!driverPathSeen) {
    return fail("a driver library path is required");
  }
  return options;
}

} // namespace mqss::submitter::probe
