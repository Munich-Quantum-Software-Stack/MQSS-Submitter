/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file consumer.cpp
/// @brief Compiles and links against the INSTALLED mqss_submitter, from
///        outside this source tree. Proves the exported target is usable and
///        that no QDMI header leaked into the installed interface.

#include <cstdio>
#include <mqss/submitter/ISubmitter.h>

int main() {
  const auto version = mqss::submitter::clientAbiVersion();
  std::printf("%u.%u.%u\n", version.major, version.minor, version.patch);

  // Must resolve without any QDMI header on the include path: if this
  // compiles, the seam held through the install.
  const auto parsed = mqss::submitter::parseAbiVersion("1.3.3");
  return parsed.has_value() ? 0 : 1;
}
