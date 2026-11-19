/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "Session.h"

#include "Config.h"
#include "DeviceLibrary.h"
#include "DriverState.h"
#include "Jobs.h"
#include "Qdmi.h"
#include "TestHooks.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mqss::qdmi_driver {
namespace {

bool isSessionParameter(QDMI_Session_Parameter param) {
  return param < QDMI_SESSION_PARAMETER_MAX ||
         (param >= QDMI_SESSION_PARAMETER_CUSTOM1 &&
          param <= QDMI_SESSION_PARAMETER_CUSTOM5);
}

bool isSessionProperty(QDMI_Session_Property prop) {
  return prop < QDMI_SESSION_PROPERTY_MAX ||
         (prop >= QDMI_SESSION_PROPERTY_CUSTOM1 &&
          prop <= QDMI_SESSION_PROPERTY_CUSTOM5);
}

// LIBRARYVERSION answers longer than this cannot be this binary's version;
// they fail the check without being read.
constexpr std::size_t MaxLibraryVersionBytes = 64;

QDMI_Device_Session_Parameter deviceParameter(DeviceParameter parameter) {
  switch (parameter) {
  case DeviceParameter::Token:
    return QDMI_DEVICE_SESSION_PARAMETER_TOKEN;
  case DeviceParameter::BaseUrl:
    return QDMI_DEVICE_SESSION_PARAMETER_BASEURL;
  case DeviceParameter::Custom1:
    return QDMI_DEVICE_SESSION_PARAMETER_CUSTOM1;
  case DeviceParameter::Custom2:
    return QDMI_DEVICE_SESSION_PARAMETER_CUSTOM2;
  case DeviceParameter::Custom3:
    return QDMI_DEVICE_SESSION_PARAMETER_CUSTOM3;
  case DeviceParameter::Custom4:
    return QDMI_DEVICE_SESSION_PARAMETER_CUSTOM4;
  case DeviceParameter::Custom5:
    return QDMI_DEVICE_SESSION_PARAMETER_CUSTOM5;
  }
  return QDMI_DEVICE_SESSION_PARAMETER_MAX; // unreachable
}

// Sets a device session's parameters: TOKEN, then BASEURL and CUSTOM1-CUSTOM5
// as the config line has them, each as a NUL-terminated string. The TOKEN is
// the client's if it is non-empty, otherwise the config line's, otherwise
// none.
int setDeviceParameters(const QDMI_Session_impl_d &session,
                        const ConfiguredDeviceEntry &entry,
                        QDMI_Device_Session deviceSession) {
  const DeviceFunctions &fn = entry.library->functions;
  const auto &parameters = entry.config.parameters;
  const std::string *token = nullptr;
  if (session.token && !session.token->empty()) {
    token = &*session.token;
  } else if (const auto found = parameters.find(DeviceParameter::Token);
             found != parameters.end()) {
    token = &found->second;
  }
  if (token != nullptr) {
    const int status = fn.sessionSetParameter(
        deviceSession, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, token->size() + 1,
        token->c_str());
    if (status < 0) {
      return status;
    }
  }
  for (const auto &[parameter, value] : parameters) {
    if (parameter == DeviceParameter::Token) {
      continue;
    }
    const int status =
        fn.sessionSetParameter(deviceSession, deviceParameter(parameter),
                               value.size() + 1, value.c_str());
    if (status < 0) {
      return status;
    }
  }
  return QDMI_SUCCESS;
}

// Opens one device session and wraps it as a client QDMI_Device: a configured
// device's (`child` null) or one of its Child Devices'. The wrapper joins
// session->devices before any device call, so every failure leaves something
// freeDeviceSessions can unwind.
int openDeviceSession(QDMI_Session session, const ConfiguredDeviceEntry &entry,
                      QDMI_Device parent, QDMI_Child_Device child,
                      QDMI_Device &opened) {
  auto wrapper = std::make_unique<QDMI_Device_impl_d>();
  wrapper->library = entry.library;
  wrapper->session = session;
  wrapper->parent = parent;
  session->devices.push_back(std::move(wrapper));
  QDMI_Device device = session->devices.back().get();

  const DeviceFunctions &fn = entry.library->functions;
  QDMI_Device_Session deviceSession = nullptr;
  int status = fn.sessionAlloc(&deviceSession);
  if (status < 0) {
    return status;
  }
  device->deviceSession = deviceSession;
  if (child != nullptr) {
    // Set first, so the device knows which Child Device the session is for
    // before any other parameter arrives. The value is the handle itself, not
    // a pointer to it; the size is still the handle's.
    status = fn.sessionSetParameter(
        deviceSession, QDMI_DEVICE_SESSION_PARAMETER_CHILDDEVICE,
        sizeof(QDMI_Child_Device), static_cast<const void *>(child));
    if (status < 0) {
      return status;
    }
  }
  status = setDeviceParameters(*session, entry, deviceSession);
  if (status < 0) {
    return status;
  }
  status = fn.sessionInit(deviceSession);
  if (status < 0) {
    return status;
  }
  opened = device;
  return QDMI_SUCCESS;
}

// Requires the device's LIBRARYVERSION to be exactly this binary's Spec
// Version; anything else is QDMI_ERROR_NOTSUPPORTED. The strict grammar (three
// dot-separated decimal components, no leading zeros, each within 32 bits)
// gives every version exactly one spelling, so parsing strictly to this
// binary's version is the same as the text before the NUL equalling its
// canonical spelling.
int checkLibraryVersion(const DeviceFunctions &fn,
                        QDMI_Device_Session deviceSession) {
  std::size_t bytes = 0;
  int status = fn.queryDeviceProperty(
      deviceSession, QDMI_DEVICE_PROPERTY_LIBRARYVERSION, 0, nullptr, &bytes);
  if (status < 0) {
    return status;
  }
  if (bytes == 0 || bytes > MaxLibraryVersionBytes) {
    return QDMI_ERROR_NOTSUPPORTED;
  }
  std::array<char, MaxLibraryVersionBytes> buffer{};
  status =
      fn.queryDeviceProperty(deviceSession, QDMI_DEVICE_PROPERTY_LIBRARYVERSION,
                             bytes, buffer.data(), nullptr);
  if (status < 0) {
    return status;
  }
  if (std::memchr(buffer.data(), '\0', bytes) == nullptr ||
      std::string_view(buffer.data()) != MQSS_QDMI_DRIVER_SPEC_VERSION_STRING) {
    return QDMI_ERROR_NOTSUPPORTED;
  }
  return QDMI_SUCCESS;
}

// Reads a configured device's CHILDDEVICES into `children`, which stays empty
// if it has none. A malformed answer (a size that is not a multiple of the
// handle size or changes between calls, a null or a repeated handle) is
// QDMI_ERROR_FATAL.
int readChildDevices(const DeviceFunctions &fn,
                     QDMI_Device_Session deviceSession,
                     std::vector<QDMI_Child_Device> &children) {
  std::size_t bytes = 0;
  int status = fn.queryDeviceProperty(
      deviceSession, QDMI_DEVICE_PROPERTY_CHILDDEVICES, 0, nullptr, &bytes);
  if (status == QDMI_ERROR_NOTSUPPORTED) {
    return QDMI_SUCCESS;
  }
  if (status < 0) {
    return status;
  }
  if (bytes == 0) {
    return QDMI_SUCCESS;
  }
  if (bytes % sizeof(QDMI_Child_Device) != 0 ||
      bytes / sizeof(QDMI_Child_Device) > children.max_size()) {
    return QDMI_ERROR_FATAL;
  }
  children.resize(bytes / sizeof(QDMI_Child_Device));
  std::size_t secondBytes = 0;
  status = fn.queryDeviceProperty(
      deviceSession, QDMI_DEVICE_PROPERTY_CHILDDEVICES, bytes,
      static_cast<void *>(children.data()), &secondBytes);
  if (status < 0) {
    return status;
  }
  if (secondBytes != bytes) {
    return QDMI_ERROR_FATAL;
  }
  for (auto it = children.begin(); it != children.end(); ++it) {
    if (*it == nullptr || std::find(children.begin(), it, *it) != it) {
      return QDMI_ERROR_FATAL;
    }
  }
  return QDMI_SUCCESS;
}

// Opens every configured device in config order, each checked and then
// immediately followed by its children. Children are one level deep: a
// child's own CHILDDEVICES is never queried. Returns the first failing
// status; the caller unwinds.
int initDevices(QDMI_Session session) {
  for (const ConfiguredDeviceEntry &entry : driverState().devices) {
    const DeviceFunctions &fn = entry.library->functions;
    QDMI_Device parent = nullptr;
    int status = openDeviceSession(session, entry, nullptr, nullptr, parent);
    if (status < 0) {
      return status;
    }
    status = checkLibraryVersion(fn, parent->deviceSession);
    if (status < 0) {
      return status;
    }
    std::vector<QDMI_Child_Device> handles;
    status = readChildDevices(fn, parent->deviceSession, handles);
    if (status < 0) {
      return status;
    }
    parent->children.reserve(handles.size());
    for (const QDMI_Child_Device &handle : handles) {
      checkpoint("session_init.child_wrapper");
      QDMI_Device child = nullptr;
      status = openDeviceSession(session, entry, parent, handle, child);
      if (status < 0) {
        return status;
      }
      parent->children.push_back(child); // reserved: no throw
    }
  }
  return QDMI_SUCCESS;
}

} // namespace

int sessionAlloc(QDMI_Session *session) {
  if (session == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  DriverState &state = driverState();
  if (!state.initialized) {
    return QDMI_ERROR_BADSTATE;
  }
  state.sessions.push_back(std::make_unique<QDMI_Session_impl_d>());
  *session = state.sessions.back().get();
  return QDMI_SUCCESS;
}

// Only TOKEN is supported. A null `value` is a support probe, allowed in any
// state; otherwise the session must not be initialized yet, and the value must
// be NUL-terminated within `size`. The TOKEN replaces any earlier one.
int sessionSetParameter(QDMI_Session session, QDMI_Session_Parameter param,
                        std::size_t size, const void *value) {
  if (session == nullptr || !isSessionParameter(param)) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (param != QDMI_SESSION_PARAMETER_TOKEN) {
    return QDMI_ERROR_NOTSUPPORTED;
  }
  if (value == nullptr) {
    return QDMI_SUCCESS; // a support probe, in any state
  }
  if (session->initialized) {
    return QDMI_ERROR_BADSTATE;
  }
  const auto *text = static_cast<const char *>(value);
  if (size == 0 || std::memchr(text, '\0', size) == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  session->token = std::string(text);
  return QDMI_SUCCESS;
}

int sessionInit(QDMI_Session session) {
  if (session == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (session->initialized) {
    return QDMI_ERROR_BADSTATE;
  }
  int status = QDMI_ERROR_FATAL;
  try {
    status = initDevices(session);
  } catch (const std::bad_alloc &) {
    status = QDMI_ERROR_OUTOFMEM;
  } catch (...) {
    status = QDMI_ERROR_FATAL;
  }
  if (status < 0) {
    // Everything this call created is freed, and the session is back to
    // allocated: its parameters may change and session_init may run again.
    freeDeviceSessions(*session);
    return status;
  }
  session->initialized = true;
  return QDMI_SUCCESS; // warnings from single steps are not passed on
}

int sessionQuerySessionProperty(QDMI_Session session,
                                QDMI_Session_Property prop, std::size_t size,
                                void *value, std::size_t *sizeRet) {
  if (session == nullptr || !isSessionProperty(prop)) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (!session->initialized) {
    return QDMI_ERROR_BADSTATE;
  }
  if (prop != QDMI_SESSION_PROPERTY_DEVICES) {
    return QDMI_ERROR_NOTSUPPORTED;
  }
  const std::size_t bytes = session->devices.size() * sizeof(QDMI_Device);
  if (value != nullptr) {
    if (size < bytes) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    auto *devices = static_cast<QDMI_Device *>(value);
    for (std::size_t i = 0; i < session->devices.size(); ++i) {
      devices[i] = session->devices[i].get();
    }
  }
  if (sizeRet != nullptr) {
    *sizeRet = bytes;
  }
  return QDMI_SUCCESS;
}

void freeDeviceSessions(QDMI_Session_impl_d &session) noexcept {
  // Reverse order without std::ranges (see the unloading rule in Qdmi.h).
  // NOLINTNEXTLINE(modernize-loop-convert)
  for (auto it = session.devices.rbegin(); it != session.devices.rend(); ++it) {
    const QDMI_Device_impl_d &device = **it;
    if (device.deviceSession == nullptr) {
      continue; // its alloc failed or never ran
    }
    try {
      device.library->functions.sessionFree(device.deviceSession);
    } catch (...) { // NOLINT(bugprone-empty-catch) -- free the rest
    }
  }
  session.devices.clear();
}

void sessionFree(QDMI_Session session) noexcept {
  if (session == nullptr) {
    return;
  }
  auto &sessions = driverState().sessions;
  // No std::ranges algorithms (see the unloading rule in Qdmi.h).
  const auto found = std::find_if( // NOLINT(modernize-use-ranges)
      sessions.begin(), sessions.end(),
      [session](const std::unique_ptr<QDMI_Session_impl_d> &owned) {
        return owned.get() == session;
      });
  if (found == sessions.end()) {
    return; // not a live session: never dereferenced
  }
  freeSessionJobs(*session);
  freeDeviceSessions(*session);
  sessions.erase(found);
}

void freeAllSessions() noexcept {
  auto &sessions = driverState().sessions;
  while (!sessions.empty()) {
    sessionFree(sessions.back().get());
  }
}

int answerQuery(const void *data, std::size_t bytes, std::size_t size,
                void *value, std::size_t *sizeRet) {
  if (value != nullptr) {
    if (size < bytes) {
      return QDMI_ERROR_INVALIDARGUMENT;
    }
    if (bytes > 0) {
      std::memcpy(value, data, bytes);
    }
  }
  if (sizeRet != nullptr) {
    *sizeRet = bytes;
  }
  return QDMI_SUCCESS;
}

int deviceQueryDeviceProperty(QDMI_Device device, QDMI_Device_Property prop,
                              std::size_t size, void *value,
                              std::size_t *sizeRet) {
  if (device == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  if (prop == QDMI_DEVICE_PROPERTY_CHILDDEVICES) {
    // A Child Device's list is always empty (one level deep).
    if (device->children.empty()) {
      return QDMI_ERROR_NOTSUPPORTED;
    }
    return answerQuery(static_cast<const void *>(device->children.data()),
                       device->children.size() * sizeof(QDMI_Device), size,
                       value, sizeRet);
  }
  return device->library->functions.queryDeviceProperty(
      device->deviceSession, prop, size, value, sizeRet);
}

int deviceQuerySiteProperty(QDMI_Device device, QDMI_Site site,
                            QDMI_Site_Property prop, std::size_t size,
                            void *value, std::size_t *sizeRet) {
  if (device == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  return device->library->functions.querySiteProperty(
      device->deviceSession, site, prop, size, value, sizeRet);
}

int deviceQueryOperationProperty(QDMI_Device device, QDMI_Operation operation,
                                 std::size_t numSites, const QDMI_Site *sites,
                                 std::size_t numParams, const double *params,
                                 QDMI_Operation_Property prop, std::size_t size,
                                 void *value, std::size_t *sizeRet) {
  if (device == nullptr) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  return device->library->functions.queryOperationProperty(
      device->deviceSession, operation, numSites, sites, numParams, params,
      prop, size, value, sizeRet);
}

} // namespace mqss::qdmi_driver
