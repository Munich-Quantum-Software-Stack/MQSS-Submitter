/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "qdmi.hpp"

#include <array>
#include <cstddef>
#include <iostream>
#include <memory>
#include <utility>

MQSS_SHIM_NS_BEGIN

qdmi::Session::Session(std::unique_ptr<QDMIDriverLibrary> library)
    : qdmi_driver_lib(std::move(library)) {}

std::expected<qdmi::Session, qdmi::Error>
qdmi::Session::create(const std::string &driver_name, const std::string &token,
                      const std::string &username, const std::string &projectid,
                      const std::string &authfile, const std::string &authurl,
                      const std::string &password) {

  auto library = QDMIDriverLibrary::open(driver_name);
  if (!library) {
    return std::unexpected(
        Error{library.error().statusCode, library.error().detail});
  }

  Session session(std::move(*library));

  if (auto allocated =
          callFunc(session.qdmi_driver_lib->getDispatch().sessionAlloc,
                   "Failed to allocate QDMI session", &session.session);
      !allocated) {
    return std::unexpected(allocated.error());
  }

  // Each parameter is optional; a set_* on an empty value is a no-op, so this
  // reports only failures the driver actually raised.
  const std::array<std::expected<void, Error>, 6> parameters{
      session.set_token(token),         session.set_username(username),
      session.set_projectid(projectid), session.set_authfile(authfile),
      session.set_authurl(authurl),     session.set_password(password)};
  for (const auto &parameter : parameters) {
    if (!parameter) {
      return std::unexpected(parameter.error());
    }
  }

  if (auto initialized =
          callFunc(session.qdmi_driver_lib->getDispatch().sessionInit,
                   "Failed to initialize QDMI session", session.session);
      !initialized) {
    return std::unexpected(initialized.error());
  }

  return session;
}

qdmi::Session::Session(qdmi::Session &&other) noexcept
    : token(std::move(other.token)), username(std::move(other.username)),
      projectid(std::move(other.projectid)),
      authfile(std::move(other.authfile)), authurl(std::move(other.authurl)),
      password(std::move(other.password)),
      qdmi_driver_lib(std::move(other.qdmi_driver_lib)), session(other.session),
      qdmi_devices(std::move(other.qdmi_devices)) {
  // The moved-from session must not free the handle this one now owns.
  other.session = nullptr;
  other.qdmi_devices.clear();
}

qdmi::Session::~Session() {
  if (session != nullptr && qdmi_driver_lib != nullptr) {
    qdmi_driver_lib->getDispatch().sessionFree(session);
    session = nullptr;
  }
  qdmi_devices.clear();
}

std::expected<void, qdmi::Error>
qdmi::Session::set_token(const std::string &token_) {
  token = token_;
  if (token.empty()) {
    return {};
  }
  return callFunc(qdmi_driver_lib->getDispatch().sessionSetParameter,
                  "Failed to set token for the session", session,
                  QDMI_SESSION_PARAMETER_TOKEN, token.length() + 1,
                  token.c_str());
}

std::expected<void, qdmi::Error>
qdmi::Session::set_username(const std::string &username_) {
  username = username_;
  if (username.empty()) {
    return {};
  }
  return callFunc(qdmi_driver_lib->getDispatch().sessionSetParameter,
                  "Failed to set username for the session", session,
                  QDMI_SESSION_PARAMETER_USERNAME, username.length() + 1,
                  username.c_str());
}

std::expected<void, qdmi::Error>
qdmi::Session::set_projectid(const std::string &projectid_) {
  projectid = projectid_;
  if (projectid.empty()) {
    return {};
  }
  return callFunc(qdmi_driver_lib->getDispatch().sessionSetParameter,
                  "Failed to set project id for the session", session,
                  QDMI_SESSION_PARAMETER_PROJECTID, projectid.length() + 1,
                  projectid.c_str());
}

std::expected<void, qdmi::Error>
qdmi::Session::set_authfile(const std::string &authfile_) {
  authfile = authfile_;
  if (authfile.empty()) {
    return {};
  }
  return callFunc(qdmi_driver_lib->getDispatch().sessionSetParameter,
                  "Failed to set authfile for the session", session,
                  QDMI_SESSION_PARAMETER_AUTHFILE, authfile.length() + 1,
                  authfile.c_str());
}

std::expected<void, qdmi::Error>
qdmi::Session::set_authurl(const std::string &authurl_) {
  authurl = authurl_;
  if (authurl.empty()) {
    return {};
  }
  return callFunc(qdmi_driver_lib->getDispatch().sessionSetParameter,
                  "Failed to set authurl for the session", session,
                  QDMI_SESSION_PARAMETER_AUTHURL, authurl.length() + 1,
                  authurl.c_str());
}

std::expected<void, qdmi::Error>
qdmi::Session::set_password(const std::string &password_) {
  password = password_;
  if (password.empty()) {
    return {};
  }
  return callFunc(qdmi_driver_lib->getDispatch().sessionSetParameter,
                  "Failed to set password for the session", session,
                  QDMI_SESSION_PARAMETER_PASSWORD, password.length() + 1,
                  password.c_str());
}

std::expected<std::vector<qdmi::Device>, qdmi::Error>
qdmi::Session::get_devices() {
  if (session == nullptr) {
    return std::unexpected(
        Error{QDMI_ERROR_BADSTATE, "Session is not initialized"});
  }

  const auto *dispatch = &qdmi_driver_lib->getDispatch();

  if (!qdmi_devices.empty()) {
    std::vector<qdmi::Device> device_list;
    device_list.reserve(qdmi_devices.size());
    for (const auto &device : qdmi_devices) {
      device_list.emplace_back(device, dispatch);
    }
    return device_list;
  }

  size_t num_devices = 0;
  if (auto queried = callFunc(dispatch->sessionQuerySessionProperty,
                              "Failed to get number of devices", session,
                              QDMI_SESSION_PROPERTY_DEVICES, std::size_t{0},
                              nullptr, &num_devices);
      !queried) {
    return std::unexpected(queried.error());
  }

  if (num_devices == 0) {
    return std::vector<qdmi::Device>{};
  }

  qdmi_devices.resize(num_devices / sizeof(QDMI_Device));
  if (auto queried = callFunc(dispatch->sessionQuerySessionProperty,
                              "Failed to get devices", session,
                              QDMI_SESSION_PROPERTY_DEVICES, num_devices,
                              qdmi_devices.data(), nullptr);
      !queried) {
    return std::unexpected(queried.error());
  }

  std::vector<qdmi::Device> device_list;
  device_list.reserve(qdmi_devices.size());
  for (const auto &device : qdmi_devices) {
    device_list.emplace_back(device, dispatch);
  }

  return device_list;
}

MQSS_SHIM_NS_END
