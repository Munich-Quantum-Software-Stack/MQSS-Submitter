/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "probe/Probe.h"
#include "probe/ProbeOptions.h"
#include "probe/Report.h"

#include <fstream>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

int main(int argc, char **argv) {
  std::vector<std::string_view> arguments;
  arguments.reserve(static_cast<std::size_t>(argc > 0 ? argc - 1 : 0));
  for (int index = 1; index < argc; ++index) {
    arguments.emplace_back(argv[index]);
  }

  const auto options = mqss::submitter::probe::parseOptions(arguments);
  if (!options.has_value()) {
    std::cerr << "mqss-submitter-probe: " << options.error() << "\n\n"
              << mqss::submitter::probe::helpText();
    return 2;
  }
  if (options->helpRequested) {
    std::cout << mqss::submitter::probe::helpText();
    return 0;
  }

  const std::string markdown = mqss::submitter::probe::renderMarkdown(
      mqss::submitter::probe::probeDriver(*options));

  if (!options->outPath.has_value()) {
    std::cout << markdown;
    return 0;
  }
  std::ofstream out(*options->outPath);
  if (!out) {
    std::cerr << "mqss-submitter-probe: cannot write "
              << options->outPath->string() << "\n";
    return 2;
  }
  out << markdown;
  // An unsupported or failing call is the report's content, not this tool's
  // failure: a completed run always exits 0.
  return 0;
}
