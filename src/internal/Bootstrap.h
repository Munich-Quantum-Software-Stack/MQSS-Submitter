/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <expected>
#include <functional>
#include <internal/SessionParameters.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Version.h>
#include <optional>
#include <string_view>

namespace mqss::submitter::internal {

/// @brief Resolves a mandated symbol's name to its address inside a loaded
/// Driver library, or `nullptr` if the symbol is absent. Mirrors `dlsym`'s
/// contract without depending on it, so the frozen bootstrap subset
/// is testable against a fake symbol table before any real `dlopen` exists.
using SymbolResolver = std::function<void *(std::string_view symbolName)>;

/// @brief The outcome of successfully establishing a Driver's Spec Version.
struct BootstrapResult {
  /// @brief The Spec Version this build matched exactly.
  SpecVersion version;
  /// @brief Whether both `QDMI_driver_init` and `QDMI_driver_shutdown` were
  /// resolved. These are not part of the QDMI Spec, so many Drivers don't
  /// export them; their absence is recorded here, never a refusal.
  bool hasDriverLifecycleHooks = false;
  /// @brief The already-allocated, parameterized and initialized
  /// `QDMI_Session` established while identifying the Spec Version.
  /// Ownership passes to the caller (one Session per
  /// loaded Driver, reused for its whole lifetime) -- `establishSpecVersion`
  /// never frees it on this path, only on its own refusal paths.
  void *session = nullptr;
  /// @brief Resolved `QDMI_session_free`, mandated and already validated
  /// present. The caller's only route to it: the resolver passed to
  /// `establishSpecVersion` is not retained past the call.
  void (*sessionFree)(void *session) = nullptr;
  /// @brief Resolved `QDMI_session_query_session_property`, reused by the
  /// caller to enumerate the session's Devices without re-resolving it.
  void *sessionQuerySessionProperty = nullptr;
  /// @brief Resolved `QDMI_device_query_device_property`, reused by the
  /// caller to read further Device properties (e.g. name) without
  /// re-resolving it.
  void *deviceQueryDeviceProperty = nullptr;
};

/// @brief Establishes a Driver's Spec Version via the frozen
/// bootstrap subset: resolves the mandated symbols, walks
/// `QDMI_session_alloc` → `QDMI_session_set_parameter(TOKEN, "")` →
/// `QDMI_session_init` → `QDMI_session_query_session_property(DEVICES)` →
/// `QDMI_device_query_device_property(LIBRARYVERSION)`, parses the result
/// strictly as semver, and matches it exactly against
/// `SupportedSpecVersions`. The empty token is a minimal default, not
/// credential support: some real Drivers refuse
/// `QDMI_session_init` outright unless a token -- possibly empty -- was set
/// first.
/// @param resolve Resolves a mandated symbol's name to its address.
/// @param assertedVersion An optional caller-supplied version to assert
/// against; when present, disagreement with the queried version is a
/// refusal.
/// @param sessionParameters The caller-supplied session parameters.
/// Each is set via `QDMI_session_set_parameter` only when present, except
/// `token`, which is always set (defaulting to an empty string) to satisfy
/// Drivers that refuse `QDMI_session_init` without one. A parameter the
/// Driver refuses -- reported as `QDMI_ERROR_NOTSUPPORTED` -- is a refusal
/// naming which parameter, never silently dropped.
/// @return The identified Spec Version, driver-lifecycle-hook presence and
/// the live Session (whose ownership passes to the caller), or the `Error`
/// explaining the refusal (having already freed the Session, if one was
/// allocated).
[[nodiscard]] std::expected<BootstrapResult, Error>
establishSpecVersion(const SymbolResolver &resolve,
                     std::optional<SpecVersion> assertedVersion = std::nullopt,
                     const SessionParameters &sessionParameters = {});

} // namespace mqss::submitter::internal
