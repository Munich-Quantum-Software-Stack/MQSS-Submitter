/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include "probe/Report.h"

#include <expected>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/ScaledValue.h>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mqss::submitter::probe {

/// @brief The stable, printable name of an `ErrorCode`.
/// @param code The code to name.
/// @return The enumerator's name, e.g. `"PermissionDenied"`.
[[nodiscard]] std::string_view toString(ErrorCode code);

/// @brief Classifies a failure: absence (`NotSupported`/`NotImplemented`) is
/// `Verdict::Unsupported`, everything else is `Verdict::Error`. A probe
/// report's whole value rests on keeping those two apart.
/// @param call The call being reported.
/// @param error The failure to classify.
/// @return The classified Row.
[[nodiscard]] Row rowFromError(std::string call, const Error &error);

/// @brief Builds a skipped Row.
/// @param call The call that was not attempted.
/// @param reason Why it was not attempted.
/// @return The skipped Row.
[[nodiscard]] Row skippedRow(std::string call, std::string reason);

/// @brief Builds a Row from any `std::expected<T, Error>` returned by the
/// public interface.
/// @param call The call being reported.
/// @param result The call's result.
/// @param formatter Turns a successful value into the Row's detail.
/// @return The classified Row.
template <typename T, typename Formatter>
[[nodiscard]] Row rowFrom(std::string call,
                          const std::expected<T, Error> &result,
                          Formatter formatter) {
  if (!result.has_value()) {
    return rowFromError(std::move(call), result.error());
  }
  return Row{.call = std::move(call),
             .verdict = Verdict::Supported,
             .detail = formatter(result.value())};
}

/// @brief Builds a Row from a `std::expected<void, Error>`.
/// @param call The call being reported.
/// @param result The call's result.
/// @param detailOnSuccess The detail to record when the call succeeded.
/// @return The classified Row.
[[nodiscard]] Row rowFromVoid(std::string call,
                              const std::expected<void, Error> &result,
                              std::string detailOnSuccess);

/// @brief Builds a Row from a `Site` accessor's `std::optional`. An empty
/// optional means the Device does not report that property, which is
/// absence, not failure.
/// @param call The call being reported.
/// @param value The accessor's result.
/// @param formatter Turns a present value into the Row's detail.
/// @return The classified Row.
template <typename T, typename Formatter>
[[nodiscard]] Row rowFromOptional(std::string call,
                                  const std::optional<T> &value,
                                  Formatter formatter) {
  if (!value.has_value()) {
    return Row{.call = std::move(call),
               .verdict = Verdict::Unsupported,
               .detail = "not reported by this Device"};
  }
  return Row{.call = std::move(call),
             .verdict = Verdict::Supported,
             .detail = formatter(*value)};
}

/// @brief Formats a `ScaledValue` as `"<scaled> <unit> (raw <raw>)"`.
/// @param value The value to format.
/// @return The formatted string.
template <Dimension D>
[[nodiscard]] std::string formatScaled(const ScaledValue<D> &value) {
  return std::to_string(value.scaled()) + " " + std::string(value.unit()) +
         " (raw " + std::to_string(value.raw()) + ")";
}

} // namespace mqss::submitter::probe
