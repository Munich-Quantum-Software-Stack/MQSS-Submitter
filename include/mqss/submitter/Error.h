/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <string>
#include <utility>

namespace mqss::submitter {

/// @brief The stable domain error code every fallible call in this library
/// fails with.
enum class ErrorCode {
  Fatal,
  OutOfMem,
  NotImplemented,
  LibNotFound,
  NotFound,
  OutOfRange,
  InvalidArgument,
  PermissionDenied,
  NotSupported,
  BadState,
  Timeout,
  WarnGeneral,
};

/// @brief The one error type every fallible call in this library returns
/// through `std::expected<T, Error>`. Carries a stable domain error code and
/// an owned diagnostic message.
class Error {
public:
  /// @brief Constructs an Error from its constituent fields.
  /// @param code The stable domain error code.
  /// @param message An owned, human-readable diagnostic message.
  Error(ErrorCode code, std::string message)
      : code_(code), message_(std::move(message)) {}

  /// @brief Returns the stable domain error code.
  /// @return The domain error code.
  [[nodiscard]] ErrorCode code() const { return code_; }

  /// @brief Returns the diagnostic message.
  /// @return The diagnostic message.
  [[nodiscard]] const std::string &message() const { return message_; }

private:
  ErrorCode code_;
  std::string message_;
};

} // namespace mqss::submitter
