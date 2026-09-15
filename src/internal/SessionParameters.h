/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <optional>
#include <string>

namespace mqss::submitter::internal {

/// @brief The six QDMI session parameters, gathered from a public
/// options struct before a Driver's Session is established. Each is
/// independently optional; `token` defaults to an empty string when absent
/// rather than being skipped (see `establishSpecVersion`), since some real
/// Drivers refuse `QDMI_session_init` outright unless a token -- possibly
/// empty -- was set first.
struct SessionParameters {
  std::optional<std::string> token;
  std::optional<std::string> authFile;
  std::optional<std::string> authUrl;
  std::optional<std::string> username;
  std::optional<std::string> password;
  std::optional<std::string> projectId;
};

} // namespace mqss::submitter::internal
