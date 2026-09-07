/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include "qdmi_lib.hpp"
#include "shim/ShimNamespace.h" // MQSS_SHIM_NS_*, MQSS_SHIM_QDMI_*

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

MQSS_SHIM_QDMI_BEGIN
#include <qdmi/client.h>
MQSS_SHIM_QDMI_END

MQSS_SHIM_NS_BEGIN

namespace qdmi {

/// @brief A QDMI call that did not return QDMI_SUCCESS.
struct Error {
  /// @brief The QDMI status code, as returned by the driver.
  int statusCode{};
  /// @brief The QDMI status name plus the caller's context, for logs.
  std::string detail;
};

/// @brief Name a QDMI status code.
/// @param statusCode The status code to name.
/// @return The QDMI constant's own name, e.g. `QDMI_ERROR_NOTFOUND`.
[[nodiscard]] std::string_view qdmiStatusName(int statusCode) noexcept;

/// @brief Call a QDMI entry point and turn a non-success status into an Error.
/// @param func The entry point to call.
/// @param context What the call was for, used in the error detail.
/// @param args The entry point's arguments.
/// @return Nothing on QDMI_SUCCESS (QDMI_WARN_GENERAL is a success that is
///         logged), or an Error naming the status and the context.
template <typename Func, typename... Args>
[[nodiscard]] std::expected<void, Error>
callFunc(Func func, std::string_view context, Args &&...args) {
  const int statusCode = func(std::forward<Args>(args)...);
  if (statusCode == QDMI_SUCCESS) {
    return {};
  }
  if (statusCode == QDMI_WARN_GENERAL) {
    // Preserves the existing behaviour: a warning is logged, not a failure.
    std::cout << std::string(context) + " : " +
                     std::string(qdmiStatusName(statusCode))
              << '\n';
    return {};
  }
  return std::unexpected(
      Error{statusCode, std::string(context) + " : " +
                            std::string(qdmiStatusName(statusCode))});
}

enum class OperationScope {
  LOCAL,  ///< Applied to specific qubits (targeted gates)
  GLOBAL, ///< Applied to entire device at once
  ZONED   ///< Applied to zones (regions) of the device
};

inline std::string operation_scope_to_string(OperationScope scope) {
  switch (scope) {
  case OperationScope::LOCAL:
    return "LOCAL";
  case OperationScope::GLOBAL:
    return "GLOBAL";
  case OperationScope::ZONED:
    return "ZONED";
  default:
    return "UNKNOWN";
  }
}

inline std::ostream &operator<<(std::ostream &os, OperationScope scope) {
  os << operation_scope_to_string(scope);
  return os;
}

class Site {
public:
  explicit Site(QDMI_Device device, QDMI_Site site,
                const QdmiDispatch *dispatch = nullptr)
      : device(device), site(site), dispatch(dispatch) {}
  Site(const Site &other) = default;
  Site(Site &&other) noexcept
      : device(other.device), site(other.site), dispatch(other.dispatch) {
    other.device = nullptr;
    other.site = nullptr;
  }
  Site &operator=(const Site &other) = default;
  Site &operator=(Site &&other) noexcept {
    if (this != &other) {
      device = other.device;
      site = other.site;
      dispatch = other.dispatch;
      other.device = nullptr;
      other.site = nullptr;
    }
    return *this;
  }

  ~Site() {
    device = nullptr;
    site = nullptr;
  };

  friend class Operation;

  [[nodiscard]] std::expected<size_t, Error> get_id() const;
  [[nodiscard]] std::expected<double, Error> get_t1() const;
  [[nodiscard]] std::expected<double, Error> get_t2() const;
  [[nodiscard]] std::expected<std::string, Error> get_name() const;
  [[nodiscard]] int64_t get_x_coordinate() const;
  [[nodiscard]] int64_t get_y_coordinate() const;
  [[nodiscard]] int64_t get_z_coordinate() const;
  [[nodiscard]] bool is_zone() const;
  [[nodiscard]] uint64_t get_x_extent() const;
  [[nodiscard]] uint64_t get_y_extent() const;
  [[nodiscard]] uint64_t get_z_extent() const;

  [[nodiscard]] uint64_t get_module_index() const;
  [[nodiscard]] uint64_t get_submodule_index() const;

private:
  QDMI_Device device;
  QDMI_Site site;
  /// @brief Borrowed from the owning Session; never owned, and valid only for
  ///        as long as that Session is.
  const QdmiDispatch *dispatch{nullptr};
};

class Operation {
public:
  explicit Operation(QDMI_Device device, QDMI_Operation operation,
                     const QdmiDispatch *dispatch = nullptr)
      : device(device), operation(operation), dispatch(dispatch) {}
  Operation(const Operation &other) = default;
  Operation(Operation &&other) noexcept
      : device(other.device), operation(other.operation),
        dispatch(other.dispatch) {
    other.device = nullptr;
    other.operation = nullptr;
  }
  Operation &operator=(const Operation &other) = default;
  Operation &operator=(Operation &&other) noexcept {
    if (this != &other) {
      device = other.device;
      operation = other.operation;
      dispatch = other.dispatch;
      other.device = nullptr;
      other.operation = nullptr;
    }
    return *this;
  }
  ~Operation() {
    device = nullptr;
    operation = nullptr;
  }

  [[nodiscard]] std::expected<std::string, Error> get_name() const;
  [[nodiscard]] std::expected<size_t, Error> get_num_qubits() const;
  [[nodiscard]] std::expected<size_t, Error> get_num_parameters() const;
  [[nodiscard]] std::expected<double, Error>
  get_duration(const std::vector<std::reference_wrapper<Site>> &sites = {},
               const std::vector<double> &parameters = {}) const;
  [[nodiscard]] std::expected<double, Error>
  get_fidelity(const std::vector<std::reference_wrapper<Site>> &sites = {},
               const std::vector<double> &parameters = {}) const;

  [[nodiscard]] std::expected<double, Error> get_mean_shuttling_speed(
      const std::vector<std::reference_wrapper<Site>> &sites = {},
      const std::vector<double> &parameters = {}) const;
  [[nodiscard]] std::expected<double, Error> get_idling_fidelity(
      const std::vector<std::reference_wrapper<Site>> &sites = {},
      const std::vector<double> &parameters = {}) const;
  [[nodiscard]] std::expected<double, Error> get_interaction_radius(
      const std::vector<std::reference_wrapper<Site>> &sites = {},
      const std::vector<double> &parameters = {}) const;

  [[nodiscard]] std::expected<double, Error> get_blocking_radius(
      const std::vector<std::reference_wrapper<Site>> &sites = {},
      const std::vector<double> &parameters = {}) const;

  [[nodiscard]] std::expected<std::vector<std::vector<Site>>, Error>
  get_applicable_sites() const;

  [[nodiscard]] std::expected<std::vector<std::pair<Site, Site>>, Error>
  get_connectivity() const;

  [[nodiscard]] std::expected<bool, Error>
  is_applicable_to(const std::vector<Site> &sites) const;

  [[nodiscard]] std::expected<bool, Error> is_zoned() const;

  [[nodiscard]] std::expected<bool, Error> is_local() const;

  [[nodiscard]] std::expected<std::string, Error> get_scope_type() const;

  [[nodiscard]] std::expected<std::vector<Site>, Error>
  get_applicable_zones() const;

  template <typename T>
  [[nodiscard]] std::expected<std::vector<T>, Error> query_operation_property(
      QDMI_Operation_Property property,
      const std::vector<std::reference_wrapper<Site>> &sites = {},
      const std::vector<double> &parameters = {}) const;

private:
  QDMI_Device device;
  QDMI_Operation operation;
  /// @brief Borrowed from the owning Session; never owned, and valid only for
  ///        as long as that Session is.
  const QdmiDispatch *dispatch{nullptr};
};

using JobResultVariant =
    std::variant<std::vector<std::string>, std::map<std::string, size_t>,
                 std::vector<std::pair<double, double>>,
                 std::map<std::string, std::pair<double, double>>,
                 std::vector<double>, std::map<std::string, double>>;

class Job {

public:
  explicit Job(QDMI_Job job, const QdmiDispatch *dispatch = nullptr)
      : job(job), dispatch(dispatch) {}
  Job(const Job &other) = delete;
  Job &operator=(const Job &other) = delete;
  Job(Job &&other) noexcept;
  Job &operator=(Job &&other) = delete;
  ~Job();

  [[nodiscard]] std::expected<void, Error> submit();
  [[nodiscard]] std::expected<void, Error> cancel();
  [[nodiscard]] std::expected<QDMI_Job_Status, Error> status();
  [[nodiscard]] std::expected<void, Error> wait(size_t timeout = 0);
  [[nodiscard]] std::expected<std::optional<JobResultVariant>, Error>
  results(QDMI_Job_Result result);

  template <typename T>
  [[nodiscard]] std::expected<std::vector<T>, Error>
  query_property(QDMI_Job_Property property) const;

  [[nodiscard]] std::expected<std::string, Error> get_id() const;
  [[nodiscard]] std::expected<QDMI_Program_Format, Error>
  get_program_format() const;
  [[nodiscard]] std::expected<size_t, Error> get_num_shots() const;

private:
  QDMI_Job job;
  /// @brief Borrowed from the owning Session; never owned, and valid only for
  ///        as long as that Session is.
  const QdmiDispatch *dispatch{nullptr};

  template <typename T>
  auto get_results(QDMI_Job_Result result_type)
      -> std::expected<std::vector<T>, Error>;

  static std::vector<std::string> splitString(const std::string &str,
                                              const std::string &delimiter);
};

class Device {
public:
  explicit Device(QDMI_Device device, const QdmiDispatch *dispatch = nullptr)
      : device(device), dispatch(dispatch) {}
  Device(const Device &other) = default;
  Device(Device &&other) noexcept
      : device(other.device), dispatch(other.dispatch) {
    other.device = nullptr;
  }
  Device &operator=(const Device &other) = default;
  Device &operator=(Device &&other) noexcept {
    if (this != &other) {
      device = other.device;
      dispatch = other.dispatch;
      other.device = nullptr;
    }
    return *this;
  }
  ~Device() { device = nullptr; };

  [[nodiscard]] std::expected<std::string, Error> get_name() const;
  [[nodiscard]] std::expected<std::string, Error> get_version() const;
  [[nodiscard]] std::expected<size_t, Error> get_status() const;
  [[nodiscard]] std::expected<std::string, Error> get_library_version() const;
  [[nodiscard]] std::expected<size_t, Error> get_num_qubits() const;
  [[nodiscard]] std::expected<std::vector<Site>, Error> get_sites() const;
  [[nodiscard]] std::expected<std::vector<Operation>, Error>
  get_operations() const;
  [[nodiscard]] std::expected<std::vector<std::pair<Site, Site>>, Error>
  get_coupling_map() const;
  [[nodiscard]] std::expected<bool, Error> needs_calibration() const;

  [[nodiscard]] std::expected<std::vector<QDMI_Program_Format>, Error>
  get_supported_program_formats() const;

  [[nodiscard]] std::expected<Job, Error>
  create_job(QDMI_Program_Format format, const std::string &prog,
             const size_t &num_shots = 1024) const;

  [[nodiscard]] std::expected<std::string, Error> get_length_unit() const;
  [[nodiscard]] std::expected<double, Error> get_length_scale_factor() const;
  [[nodiscard]] std::expected<std::string, Error> get_duration_unit() const;
  [[nodiscard]] std::expected<double, Error> get_duration_scale_factor() const;
  [[nodiscard]] std::expected<uint64_t, Error> get_min_atom_distance() const;

  [[nodiscard]] QDMI_Device_Pulse_Support_Level get_pulse_support() const;

  [[nodiscard]] bool supports_pulse_control() const;
  [[nodiscard]] bool supports_site_pulse() const;
  [[nodiscard]] bool supports_channel_pulse() const;

private:
  QDMI_Device device;
  /// @brief Borrowed from the owning Session; never owned, and valid only for
  ///        as long as that Session is.
  const QdmiDispatch *dispatch{nullptr};

  template <typename T>
  auto query_property(QDMI_Device_Property property,
                      std::string_view context) const;
};

class Session {
public:
  /// @brief Open a QDMI driver and initialise a session on it.
  ///
  /// A factory rather than a public constructor: opening the driver library,
  /// resolving its symbols and initialising the session can each fail, and a
  /// constructor has nowhere to report that but an exception -- which is
  /// exactly what used to kill both daemons on a config typo.
  /// @param driver_name The driver library to load, or empty to fall back to
  ///        the QDMI_DRIVER_LIB_NAME environment variable.
  /// @param token The client authentication token.
  /// @param username The username to authenticate with, or empty.
  /// @param projectid The project id to authenticate with, or empty.
  /// @param authfile The auth file to authenticate with, or empty.
  /// @param authurl The auth URL to authenticate with, or empty.
  /// @param password The password to authenticate with, or empty.
  /// @return The initialised session, or the Error that stopped it.
  [[nodiscard]] static std::expected<Session, Error>
  create(const std::string &driver_name = "", const std::string &token = "",
         const std::string &username = "", const std::string &projectid = "",
         const std::string &authfile = "", const std::string &authurl = "",
         const std::string &password = "");

  Session() = delete;
  Session(const Session &other) = delete;
  Session &operator=(const Session &other) = delete;
  Session(Session &&other) noexcept;
  Session &operator=(Session &&other) = delete;
  ~Session();

  /// @brief The devices this session can reach.
  /// @return One Device per device the driver reports, each borrowing this
  ///         session's dispatch, or the Error the query failed with.
  [[nodiscard]] std::expected<std::vector<Device>, Error> get_devices();

private:
  /// @brief Private: construction cannot report failure, so callers go
  ///        through create().
  explicit Session(std::unique_ptr<QDMIDriverLibrary> library);

  std::string token;
  std::string username;
  std::string projectid;
  std::string authfile;
  std::string authurl;
  std::string password;
  /// @brief Held behind a pointer because QDMIDriverLibrary is deliberately
  ///        immovable -- every handle borrows &getDispatch(), so the library
  ///        object must never relocate. The pointer moves; the object does not.
  std::unique_ptr<QDMIDriverLibrary> qdmi_driver_lib;

  QDMI_Session session{nullptr};
  std::vector<QDMI_Device> qdmi_devices;

  [[nodiscard]] std::expected<void, Error> set_token(const std::string &token);
  [[nodiscard]] std::expected<void, Error>
  set_username(const std::string &username);
  [[nodiscard]] std::expected<void, Error>
  set_projectid(const std::string &projectid);
  [[nodiscard]] std::expected<void, Error>
  set_authfile(const std::string &authfile);
  [[nodiscard]] std::expected<void, Error>
  set_authurl(const std::string &authurl);
  [[nodiscard]] std::expected<void, Error>
  set_password(const std::string &password);
};
} // namespace qdmi

MQSS_SHIM_NS_END
