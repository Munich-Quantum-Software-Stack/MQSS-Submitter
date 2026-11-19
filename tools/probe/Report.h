/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <string>
#include <vector>

namespace mqss::submitter::probe {

/// @brief What the probe observed for one call on the public interface.
enum class Verdict {
  /// @brief The call returned a value.
  Supported,
  /// @brief The call is absent on this Driver's Spec Version, or the
  /// Device does not implement it (`NotSupported`/`NotImplemented`).
  Unsupported,
  /// @brief The call failed for a reason other than absence.
  Error,
  /// @brief The probe did not attempt the call, and says why.
  Skipped,
};

/// @brief One probed call and its outcome.
struct Row {
  /// @brief The call as the caller would write it, e.g.
  /// `"Device::qubitsNum()"`.
  std::string call;
  Verdict verdict = Verdict::Skipped;
  /// @brief The `ErrorCode` name, set only when `verdict` is
  /// `Verdict::Error`; rendered as `error(<ErrorCode>)`.
  std::string errorCode;
  /// @brief The returned value, the failure message, or the skip reason.
  std::string detail;
};

/// @brief One Device's worth of probed calls, or the Driver-level preamble.
struct Section {
  std::string title;
  std::vector<Row> rows;
};

/// @brief One probe run over one Driver.
struct Report {
  std::string driverPath;
  std::vector<Section> sections;
};

/// @brief Renders a Report as Markdown: one `##` section per Device, one
/// table row per probed call.
/// @param report The report to render.
/// @return The Markdown document, ending in a newline.
[[nodiscard]] std::string renderMarkdown(const Report &report);

} // namespace mqss::submitter::probe
