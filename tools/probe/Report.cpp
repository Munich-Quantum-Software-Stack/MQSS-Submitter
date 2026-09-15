/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "probe/Report.h"

#include <string>
#include <string_view>

namespace mqss::submitter::probe {
namespace {

// A report is Markdown a human pastes into an issue, so a Driver-supplied
// string containing a pipe or a newline must not be allowed to break the
// table it lands in.
std::string escapeCell(std::string_view text) {
  std::string escaped;
  escaped.reserve(text.size());
  for (const char character : text) {
    if (character == '|') {
      escaped += "\\|";
    } else if (character == '\n' || character == '\r') {
      escaped += ' ';
    } else {
      escaped += character;
    }
  }
  return escaped;
}

std::string verdictCell(const Row &row) {
  switch (row.verdict) {
  case Verdict::Supported:
    return "supported";
  case Verdict::Unsupported:
    return "unsupported";
  case Verdict::Error:
    return "error(" + escapeCell(row.errorCode) + ")";
  case Verdict::Skipped:
    return "skipped";
  }
  return "unknown";
}

} // namespace

std::string renderMarkdown(const Report &report) {
  std::string markdown = "# QDMI Driver probe report\n\n";
  markdown += "- Driver: `" + escapeCell(report.driverPath) + "`\n";
  markdown +=
      "- Devices probed: " + std::to_string(report.sections.size()) + "\n";

  for (const Section &section : report.sections) {
    markdown += "\n## " + section.title + "\n";
    if (section.rows.empty()) {
      continue;
    }
    markdown += "\n| Call | Verdict | Detail |\n| --- | --- | --- |\n";
    for (const Row &row : section.rows) {
      markdown += "| `" + escapeCell(row.call) + "` | " + verdictCell(row) +
                  " | " + escapeCell(row.detail) + " |\n";
    }
  }
  return markdown;
}

} // namespace mqss::submitter::probe
