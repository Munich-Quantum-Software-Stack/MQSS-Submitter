/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <internal/Bootstrap.h>
#include <internal/DeviceProperties.h>
#include <limits>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Version.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mqss::submitter::internal {

namespace {

// QDMI_STATUS / QDMI_SESSION_PROPERTY_DEVICES / QDMI_DEVICE_PROPERTY_
// LIBRARYVERSION, stable across every supported Spec Version -- mirrored
// here, not included from any vendored QDMI header. Verified against every
// vendored header in tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int QdmiSuccess = 0;
constexpr int QdmiErrorNotSupported = -9;
constexpr int SessionPropertyDevices = 0;
constexpr int DevicePropertyLibraryVersion = 3;

// Opaque stand-ins for `QDMI_Session`/`QDMI_Device`. Deliberately not the
// real QDMI typedefs: the frozen bootstrap subset relies on these signatures
// having the same *shape* in all 7 supported Spec Versions, and it runs
// before the Driver's version is known, so it cannot depend on any one
// version's header.
using RawSession = void *;
using RawDevice = void *;

using SessionAllocFn = int (*)(RawSession *);
using SessionSetParameterFn = int (*)(RawSession, int, std::size_t,
                                      const void *);
using SessionInitFn = int (*)(RawSession);
using SessionQuerySessionPropertyFn = int (*)(RawSession, int, std::size_t,
                                              void *, std::size_t *);
using DeviceQueryDevicePropertyFn = int (*)(RawDevice, int, std::size_t, void *,
                                            std::size_t *);
using SessionFreeFn = void (*)(RawSession);

// The six QDMI session parameters, stable across every supported Spec
// Version like the rest of the frozen bootstrap subset. Verified against
// every vendored header in tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int SessionParameterToken = 0;
constexpr int SessionParameterAuthFile = 1;
constexpr int SessionParameterAuthUrl = 2;
constexpr int SessionParameterUsername = 3;
constexpr int SessionParameterPassword = 4;
constexpr int SessionParameterProjectId = 5;

std::string formatSpecVersion(const SpecVersion &version) {
  return std::format("{}.{}.{}", version.major, version.minor, version.patch);
}

// Parses `text` strictly as a bare `major.minor.patch` semver core: exactly
// three dot-separated, all-digit components, none with a leading zero
// unless the component is exactly "0", and each fitting in 32 bits without
// wrapping. Unparsable means refusal, not a best-effort guess.
std::optional<SpecVersion> parseSpecVersion(std::string_view text) {
  auto parseComponent =
      [](std::string_view component) -> std::optional<std::uint32_t> {
    if (component.empty() ||
        (component.size() > 1 && component.front() == '0')) {
      return std::nullopt;
    }
    std::uint32_t value = 0;
    for (const char digit : component) {
      if (digit < '0' || digit > '9') {
        return std::nullopt;
      }
      const auto digitValue = static_cast<std::uint32_t>(digit - '0');
      // Refuse rather than wrap: "4294967297" must never become 1.
      if (value >
          (std::numeric_limits<std::uint32_t>::max() - digitValue) / 10) {
        return std::nullopt;
      }
      value = (value * 10) + digitValue;
    }
    return value;
  };

  const auto firstDot = text.find('.');
  if (firstDot == std::string_view::npos) {
    return std::nullopt;
  }
  const auto secondDot = text.find('.', firstDot + 1);
  if (secondDot == std::string_view::npos ||
      text.find('.', secondDot + 1) != std::string_view::npos) {
    return std::nullopt;
  }

  const auto major = parseComponent(text.substr(0, firstDot));
  const auto minor =
      parseComponent(text.substr(firstDot + 1, secondDot - firstDot - 1));
  const auto patch = parseComponent(text.substr(secondDot + 1));
  if (!major || !minor || !patch) {
    return std::nullopt;
  }

  return SpecVersion{.major = *major, .minor = *minor, .patch = *patch};
}

std::unexpected<Error> refuseMissingSymbol(std::string_view symbolName) {
  return std::unexpected(Error{
      ErrorCode::NotFound,
      std::format("mandated bootstrap symbol not resolvable: {}", symbolName)});
}

} // namespace

std::expected<BootstrapResult, Error>
establishSpecVersion(const SymbolResolver &resolve,
                     std::optional<SpecVersion> assertedVersion,
                     const SessionParameters &sessionParameters) {
  void *sessionAllocRaw = resolve("QDMI_session_alloc");
  if (sessionAllocRaw == nullptr) {
    return refuseMissingSymbol("QDMI_session_alloc");
  }
  void *sessionSetParameterRaw = resolve("QDMI_session_set_parameter");
  if (sessionSetParameterRaw == nullptr) {
    return refuseMissingSymbol("QDMI_session_set_parameter");
  }
  void *sessionInitRaw = resolve("QDMI_session_init");
  if (sessionInitRaw == nullptr) {
    return refuseMissingSymbol("QDMI_session_init");
  }
  void *sessionQuerySessionPropertyRaw =
      resolve("QDMI_session_query_session_property");
  if (sessionQuerySessionPropertyRaw == nullptr) {
    return refuseMissingSymbol("QDMI_session_query_session_property");
  }
  void *deviceQueryDevicePropertyRaw =
      resolve("QDMI_device_query_device_property");
  if (deviceQueryDevicePropertyRaw == nullptr) {
    return refuseMissingSymbol("QDMI_device_query_device_property");
  }
  void *sessionFreeRaw = resolve("QDMI_session_free");
  if (sessionFreeRaw == nullptr) {
    return refuseMissingSymbol("QDMI_session_free");
  }

  const bool hasDriverLifecycleHooks =
      resolve("QDMI_driver_init") != nullptr &&
      resolve("QDMI_driver_shutdown") != nullptr;

  // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast) -- casting a
  // resolved symbol's address to the frozen bootstrap subset's known
  // signature is exactly what a `dlsym` caller must do.
  const auto sessionAlloc = reinterpret_cast<SessionAllocFn>(sessionAllocRaw);
  const auto sessionSetParameter =
      reinterpret_cast<SessionSetParameterFn>(sessionSetParameterRaw);
  const auto sessionInit = reinterpret_cast<SessionInitFn>(sessionInitRaw);
  const auto sessionQuerySessionProperty =
      reinterpret_cast<SessionQuerySessionPropertyFn>(
          sessionQuerySessionPropertyRaw);
  const auto deviceQueryDeviceProperty =
      reinterpret_cast<DeviceQueryDevicePropertyFn>(
          deviceQueryDevicePropertyRaw);
  const auto sessionFree = reinterpret_cast<SessionFreeFn>(sessionFreeRaw);
  // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)

  RawSession session = nullptr;
  if (sessionAlloc(&session) != QdmiSuccess) {
    return std::unexpected(
        Error{ErrorCode::Fatal, "QDMI_session_alloc failed"});
  }

  // Sets one session parameter, translating the Driver's refusal
  // into the matching ErrorCode (QDMI_ERROR_NOTSUPPORTED means the Driver
  // refuses this parameter by name, never silently) and freeing the
  // session on any failure.
  const auto setSessionParameter =
      [&](int param, std::string_view name,
          const std::string &value) -> std::expected<void, Error> {
    const int status =
        sessionSetParameter(session, param, value.size() + 1, value.c_str());
    if (status == QdmiSuccess) {
      return {};
    }
    sessionFree(session);
    const ErrorCode code = status == QdmiErrorNotSupported
                               ? ErrorCode::NotSupported
                               : ErrorCode::Fatal;
    return std::unexpected(Error{
        code, std::format("QDMI_session_set_parameter({}) refused", name)});
  };

  // TOKEN is always set, empty by default, because some real Drivers refuse
  // QDMI_session_init unless a token was set first. The other five
  // parameters are only set when the caller supplied one.
  if (auto result = setSessionParameter(SessionParameterToken, "TOKEN",
                                        sessionParameters.token.value_or(""));
      !result) {
    return std::unexpected(result.error());
  }
  struct OptionalParameter {
    int id;
    std::string_view name;
    const std::optional<std::string> *value;
  };
  const std::array<OptionalParameter, 5> optionalParameters{{
      {.id = SessionParameterAuthFile,
       .name = "AUTHFILE",
       .value = &sessionParameters.authFile},
      {.id = SessionParameterAuthUrl,
       .name = "AUTHURL",
       .value = &sessionParameters.authUrl},
      {.id = SessionParameterUsername,
       .name = "USERNAME",
       .value = &sessionParameters.username},
      {.id = SessionParameterPassword,
       .name = "PASSWORD",
       .value = &sessionParameters.password},
      {.id = SessionParameterProjectId,
       .name = "PROJECTID",
       .value = &sessionParameters.projectId},
  }};
  for (const auto &parameter : optionalParameters) {
    const auto &value = *parameter.value;
    if (!value) {
      continue;
    }
    if (auto result = setSessionParameter(parameter.id, parameter.name, *value);
        !result) {
      return std::unexpected(result.error());
    }
  }

  // A status of zero or more (QDMI_WARN_GENERAL included) is success. A
  // negative one keeps its meaning, so a Driver's NOTSUPPORTED (e.g. a
  // device of the wrong Spec Version) or PERMISSIONDENIED reaches the caller.
  if (const int initStatus = sessionInit(session); initStatus < 0) {
    sessionFree(session);
    return std::unexpected(
        Error{errorCodeForQdmiStatus(initStatus), "QDMI_session_init failed"});
  }

  const PropertyInvoke devicesInvoke = [&](std::size_t size, void *value,
                                           std::size_t *sizeRet) {
    return sessionQuerySessionProperty(session, SessionPropertyDevices, size,
                                       value, sizeRet);
  };
  const auto devices = readCheckedList<RawDevice>(devicesInvoke);
  if (!devices) {
    sessionFree(session);
    return std::unexpected(
        errorForListRead(devices.error(), "session Devices"));
  }
  if (devices->empty()) {
    sessionFree(session);
    return std::unexpected(
        Error{ErrorCode::NotFound, "Driver reported no Devices"});
  }

  std::size_t versionBytes = 0;
  deviceQueryDeviceProperty(devices->front(), DevicePropertyLibraryVersion, 0,
                            nullptr, &versionBytes);
  std::string versionString(versionBytes > 0 ? versionBytes - 1 : 0, '\0');
  deviceQueryDeviceProperty(devices->front(), DevicePropertyLibraryVersion,
                            versionBytes, versionString.data(), nullptr);

  const auto queriedVersion = parseSpecVersion(versionString);
  if (!queriedVersion) {
    sessionFree(session);
    return std::unexpected(Error{
        ErrorCode::InvalidArgument,
        std::format("unparsable Spec Version string: \"{}\"", versionString)});
  }

  const bool isSupported =
      std::ranges::find(SupportedSpecVersions, *queriedVersion) !=
      SupportedSpecVersions.end();
  if (!isSupported) {
    sessionFree(session);
    return std::unexpected(
        Error{ErrorCode::NotSupported,
              std::format("unsupported Spec Version: {}",
                          formatSpecVersion(*queriedVersion))});
  }

  if (assertedVersion && *assertedVersion != *queriedVersion) {
    sessionFree(session);
    return std::unexpected(Error{
        ErrorCode::InvalidArgument,
        std::format("asserted Spec Version {} disagrees with queried Spec "
                    "Version {}",
                    formatSpecVersion(*assertedVersion),
                    formatSpecVersion(*queriedVersion))});
  }

  return BootstrapResult{
      .version = *queriedVersion,
      .hasDriverLifecycleHooks = hasDriverLifecycleHooks,
      .session = session,
      .sessionFree = sessionFree,
      .sessionQuerySessionProperty = sessionQuerySessionPropertyRaw,
      .deviceQueryDeviceProperty = deviceQueryDevicePropertyRaw};
}

} // namespace mqss::submitter::internal
