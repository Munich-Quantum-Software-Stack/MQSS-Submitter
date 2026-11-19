/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "probe/Verdicts.h"

#include <mqss/submitter/Error.h>
#include <string>
#include <string_view>
#include <utility>

namespace mqss::submitter::probe {

std::string_view toString(const ErrorCode code) {
  switch (code) {
  case ErrorCode::Fatal:
    return "Fatal";
  case ErrorCode::OutOfMem:
    return "OutOfMem";
  case ErrorCode::NotImplemented:
    return "NotImplemented";
  case ErrorCode::LibNotFound:
    return "LibNotFound";
  case ErrorCode::NotFound:
    return "NotFound";
  case ErrorCode::OutOfRange:
    return "OutOfRange";
  case ErrorCode::InvalidArgument:
    return "InvalidArgument";
  case ErrorCode::PermissionDenied:
    return "PermissionDenied";
  case ErrorCode::NotSupported:
    return "NotSupported";
  case ErrorCode::BadState:
    return "BadState";
  case ErrorCode::Timeout:
    return "Timeout";
  case ErrorCode::WarnGeneral:
    return "WarnGeneral";
  }
  return "Unknown";
}

Row rowFromError(std::string call, const Error &error) {
  // Absence and failure are different findings: a Spec Version that simply
  // lacks a call is expected, a Device that has it and fails is not.
  const bool absent = error.code() == ErrorCode::NotSupported ||
                      error.code() == ErrorCode::NotImplemented;
  if (absent) {
    return Row{.call = std::move(call),
               .verdict = Verdict::Unsupported,
               .detail = error.message()};
  }
  return Row{.call = std::move(call),
             .verdict = Verdict::Error,
             .errorCode = std::string(toString(error.code())),
             .detail = error.message()};
}

Row skippedRow(std::string call, std::string reason) {
  return Row{.call = std::move(call),
             .verdict = Verdict::Skipped,
             .detail = std::move(reason)};
}

Row rowFromVoid(std::string call, const std::expected<void, Error> &result,
                std::string detailOnSuccess) {
  if (!result.has_value()) {
    return rowFromError(std::move(call), result.error());
  }
  return Row{.call = std::move(call),
             .verdict = Verdict::Supported,
             .detail = std::move(detailOnSuccess)};
}

} // namespace mqss::submitter::probe
