/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// Shared helpers for the mqss-qdmi-driver tests. Every test runs in its own
// process (gtest_discover_tests), dlopen()s the Driver binary itself, and
// points $QDMI_CONF at a config it writes.

#include "fixtures/MulticoreDeviceControl.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <qdmi/client.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unistd.h>
#include <vector>

namespace mqss::qdmi_driver::testing {

// dlopen()s a module for the lifetime of this object.
class LoadedModule {
public:
  explicit LoadedModule(const char *path)
      : handle_(dlopen(path, RTLD_NOW | RTLD_LOCAL)) {
    if (handle_ == nullptr) {
      const char *error = dlerror();
      throw std::runtime_error(error != nullptr ? error : path);
    }
  }
  LoadedModule(const LoadedModule &) = delete;
  LoadedModule &operator=(const LoadedModule &) = delete;
  LoadedModule(LoadedModule &&) = delete;
  LoadedModule &operator=(LoadedModule &&) = delete;
  ~LoadedModule() { dlclose(handle_); }

  [[nodiscard]] void *raw(const char *name) const {
    return dlsym(handle_, name);
  }

  template <typename Fn> [[nodiscard]] Fn *symbol(const char *name) const {
    void *address = raw(name);
    if (address == nullptr) {
      throw std::runtime_error(std::string("missing symbol ") + name);
    }
    return reinterpret_cast<Fn *>(address); // NOLINT
  }

private:
  void *handle_;
};

// Sets (or, with a null value, unsets) an environment variable and restores
// it on destruction.
class ScopedEnv {
public:
  ScopedEnv(const char *name, const char *value) : name_(name) {
    if (const char *existing = std::getenv(name); existing != nullptr) {
      previous_ = existing;
    }
    if (value != nullptr) {
      setenv(name, value, 1); // NOLINT
    } else {
      unsetenv(name); // NOLINT
    }
  }
  ScopedEnv(const ScopedEnv &) = delete;
  ScopedEnv &operator=(const ScopedEnv &) = delete;
  ScopedEnv(ScopedEnv &&) = delete;
  ScopedEnv &operator=(ScopedEnv &&) = delete;
  ~ScopedEnv() {
    if (previous_) {
      setenv(name_.c_str(), previous_->c_str(), 1); // NOLINT
    } else {
      unsetenv(name_.c_str()); // NOLINT
    }
  }

private:
  std::string name_;
  std::optional<std::string> previous_;
};

// A config file in the temp directory, removed on destruction.
class TempConfig {
public:
  explicit TempConfig(const std::string &contents) : path_(uniquePath()) {
    write(contents);
  }
  TempConfig(const TempConfig &) = delete;
  TempConfig &operator=(const TempConfig &) = delete;
  TempConfig(TempConfig &&) = delete;
  TempConfig &operator=(TempConfig &&) = delete;
  ~TempConfig() {
    std::error_code ignored;
    std::filesystem::remove(path_, ignored);
  }

  void write(const std::string &contents) const {
    std::ofstream(path_, std::ios::trunc) << contents;
  }
  [[nodiscard]] const std::string &path() const { return path_; }

private:
  static std::string uniquePath() {
    static int counter = 0;
    return (std::filesystem::temp_directory_path() /
            ("mqss-qdmi-driver-test-" + std::to_string(getpid()) + "-" +
             std::to_string(++counter) + ".conf"))
        .string();
  }

  std::string path_;
};

// One batch list the multicore fixture accepted.
struct AcceptedBatch {
  int owner;
  std::vector<int> members;
  bool operator==(const AcceptedBatch &) const = default;
};

// The multicore device library's control interface. Resets the fixture on
// construction and destruction; declare it before the Driver in a test so it
// outlives it.
class MulticoreControl {
public:
  explicit MulticoreControl(const char *path = MQSS_TEST_MULTICORE_PATH)
      : module_(path),
        reset_(module_.symbol<void()>("mqss_test_multicore_device_reset")),
        inject_(module_.symbol<void(int, int, int, int, int)>(
            "mqss_test_multicore_device_inject")),
        setLibraryVersion_(module_.symbol<void(const char *, std::size_t)>(
            "mqss_test_multicore_device_set_library_version")),
        setChildDevicesMode_(module_.symbol<void(int)>(
            "mqss_test_multicore_device_set_child_devices_mode")),
        eventCount_(module_.symbol<std::size_t()>(
            "mqss_test_multicore_device_event_count")),
        event_(module_.symbol<const char *(std::size_t)>(
            "mqss_test_multicore_device_event")),
        sessionCount_(module_.symbol<std::size_t()>(
            "mqss_test_multicore_device_session_count")),
        sessionCore_(module_.symbol<int(int)>(
            "mqss_test_multicore_device_session_core")),
        sessionParameter_(module_.symbol<const char *(int, int)>(
            "mqss_test_multicore_device_session_parameter")),
        liveSessions_(module_.symbol<std::size_t()>(
            "mqss_test_multicore_device_live_sessions")),
        throwOnJobFree_(module_.symbol<void(int)>(
            "mqss_test_multicore_device_throw_on_job_free")),
        setBatchOnly_(module_.symbol<void(int)>(
            "mqss_test_multicore_device_set_batch_only")),
        setAcceptEmptyBatch_(module_.symbol<void(int)>(
            "mqss_test_multicore_device_set_accept_empty_batch")),
        holdBatches_(module_.symbol<void(int)>(
            "mqss_test_multicore_device_hold_batches")),
        setParentBatchOnly_(module_.symbol<void(int)>(
            "mqss_test_multicore_device_set_parent_batch_only")),
        failBatches_(module_.symbol<void(int)>(
            "mqss_test_multicore_device_fail_batches")),
        liveJobs_(module_.symbol<std::size_t()>(
            "mqss_test_multicore_device_live_jobs")),
        jobCore_(
            module_.symbol<int(int)>("mqss_test_multicore_device_job_core")),
        batchCount_(module_.symbol<std::size_t()>(
            "mqss_test_multicore_device_batch_count")),
        batchOwner_(module_.symbol<int(std::size_t)>(
            "mqss_test_multicore_device_batch_owner")),
        batchSize_(module_.symbol<std::size_t(std::size_t)>(
            "mqss_test_multicore_device_batch_size")),
        batchMember_(module_.symbol<int(std::size_t, std::size_t)>(
            "mqss_test_multicore_device_batch_member")) {
    reset_();
  }
  MulticoreControl(const MulticoreControl &) = delete;
  MulticoreControl &operator=(const MulticoreControl &) = delete;
  MulticoreControl(MulticoreControl &&) = delete;
  MulticoreControl &operator=(MulticoreControl &&) = delete;
  ~MulticoreControl() { reset_(); }

  [[nodiscard]] const LoadedModule &module() const { return module_; }
  void inject(int op, int detail, int target, int nth, int status) const {
    inject_(op, detail, target, nth, status);
  }
  void setLibraryVersion(std::string_view bytes) const {
    setLibraryVersion_(bytes.data(), bytes.size());
  }
  void setChildDevicesMode(int mode) const { setChildDevicesMode_(mode); }
  [[nodiscard]] std::vector<std::string> events() const {
    std::vector<std::string> events;
    for (std::size_t i = 0; i < eventCount_(); ++i) {
      events.emplace_back(event_(i));
    }
    return events;
  }
  [[nodiscard]] std::size_t sessionCount() const { return sessionCount_(); }
  [[nodiscard]] int sessionCore(int session) const {
    return sessionCore_(session);
  }
  [[nodiscard]] std::optional<std::string> sessionParameter(int session,
                                                            int param) const {
    const char *value = sessionParameter_(session, param);
    return value != nullptr ? std::optional<std::string>(value) : std::nullopt;
  }
  [[nodiscard]] std::size_t liveSessions() const { return liveSessions_(); }
  void throwOnJobFree(bool enabled) const { throwOnJobFree_(enabled ? 1 : 0); }
  void setBatchOnly(bool enabled) const { setBatchOnly_(enabled ? 1 : 0); }
  void setAcceptEmptyBatch(bool enabled) const {
    setAcceptEmptyBatch_(enabled ? 1 : 0);
  }
  void holdBatches(bool hold) const { holdBatches_(hold ? 1 : 0); }
  void setParentBatchOnly(bool enabled) const {
    setParentBatchOnly_(enabled ? 1 : 0);
  }
  void failBatches(bool enabled) const { failBatches_(enabled ? 1 : 0); }
  [[nodiscard]] std::size_t liveJobs() const { return liveJobs_(); }
  [[nodiscard]] int jobCore(int job) const { return jobCore_(job); }
  [[nodiscard]] std::vector<AcceptedBatch> batches() const {
    std::vector<AcceptedBatch> batches;
    for (std::size_t b = 0; b < batchCount_(); ++b) {
      AcceptedBatch batch{.owner = batchOwner_(b), .members = {}};
      for (std::size_t i = 0; i < batchSize_(b); ++i) {
        batch.members.push_back(batchMember_(b, i));
      }
      batches.push_back(std::move(batch));
    }
    return batches;
  }

private:
  LoadedModule module_;
  void (*reset_)();
  void (*inject_)(int, int, int, int, int);
  void (*setLibraryVersion_)(const char *, std::size_t);
  void (*setChildDevicesMode_)(int);
  std::size_t (*eventCount_)();
  const char *(*event_)(std::size_t);
  std::size_t (*sessionCount_)();
  int (*sessionCore_)(int);
  const char *(*sessionParameter_)(int, int);
  std::size_t (*liveSessions_)();
  void (*throwOnJobFree_)(int);
  void (*setBatchOnly_)(int);
  void (*setAcceptEmptyBatch_)(int);
  void (*holdBatches_)(int);
  void (*setParentBatchOnly_)(int);
  void (*failBatches_)(int);
  std::size_t (*liveJobs_)();
  int (*jobCore_)(int);
  std::size_t (*batchCount_)();
  int (*batchOwner_)(std::size_t);
  std::size_t (*batchSize_)(std::size_t);
  int (*batchMember_)(std::size_t, std::size_t);
};

// The Driver's exported functions, resolved from a loaded Driver binary.
struct ClientApi {
  int (*driverInit)() = nullptr;
  int (*driverShutdown)() = nullptr;
  decltype(&QDMI_session_alloc) sessionAlloc = nullptr;
  decltype(&QDMI_session_set_parameter) sessionSetParameter = nullptr;
  decltype(&QDMI_session_init) sessionInit = nullptr;
  decltype(&QDMI_session_query_session_property) sessionQuerySessionProperty =
      nullptr;
  decltype(&QDMI_session_free) sessionFree = nullptr;
  decltype(&QDMI_device_query_device_property) deviceQueryDeviceProperty =
      nullptr;
  decltype(&QDMI_device_query_site_property) deviceQuerySiteProperty = nullptr;
  decltype(&QDMI_device_query_operation_property) deviceQueryOperationProperty =
      nullptr;
  decltype(&QDMI_device_create_job) deviceCreateJob = nullptr;
#if MQSS_TEST_HAS_REATTACHMENT
  decltype(&QDMI_session_retrieve_job_by_id) sessionRetrieveJobById = nullptr;
#endif
  decltype(&QDMI_job_set_parameter) jobSetParameter = nullptr;
  decltype(&QDMI_job_query_property) jobQueryProperty = nullptr;
  decltype(&QDMI_job_submit) jobSubmit = nullptr;
  decltype(&QDMI_job_cancel) jobCancel = nullptr;
  decltype(&QDMI_job_check) jobCheck = nullptr;
  decltype(&QDMI_job_wait) jobWait = nullptr;
  decltype(&QDMI_job_get_results) jobGetResults = nullptr;
  decltype(&QDMI_job_free) jobFree = nullptr;
};

inline ClientApi resolveClientApi(const LoadedModule &driver) {
  ClientApi api;
  api.driverInit = driver.symbol<int()>("QDMI_driver_init");
  api.driverShutdown = driver.symbol<int()>("QDMI_driver_shutdown");
  api.sessionAlloc =
      driver.symbol<decltype(QDMI_session_alloc)>("QDMI_session_alloc");
  api.sessionSetParameter = driver.symbol<decltype(QDMI_session_set_parameter)>(
      "QDMI_session_set_parameter");
  api.sessionInit =
      driver.symbol<decltype(QDMI_session_init)>("QDMI_session_init");
  api.sessionQuerySessionProperty =
      driver.symbol<decltype(QDMI_session_query_session_property)>(
          "QDMI_session_query_session_property");
  api.sessionFree =
      driver.symbol<decltype(QDMI_session_free)>("QDMI_session_free");
  api.deviceQueryDeviceProperty =
      driver.symbol<decltype(QDMI_device_query_device_property)>(
          "QDMI_device_query_device_property");
  api.deviceQuerySiteProperty =
      driver.symbol<decltype(QDMI_device_query_site_property)>(
          "QDMI_device_query_site_property");
  api.deviceQueryOperationProperty =
      driver.symbol<decltype(QDMI_device_query_operation_property)>(
          "QDMI_device_query_operation_property");
  api.deviceCreateJob =
      driver.symbol<decltype(QDMI_device_create_job)>("QDMI_device_create_job");
#if MQSS_TEST_HAS_REATTACHMENT
  api.sessionRetrieveJobById =
      driver.symbol<decltype(QDMI_session_retrieve_job_by_id)>(
          "QDMI_session_retrieve_job_by_id");
#endif
  api.jobSetParameter =
      driver.symbol<decltype(QDMI_job_set_parameter)>("QDMI_job_set_parameter");
  api.jobQueryProperty = driver.symbol<decltype(QDMI_job_query_property)>(
      "QDMI_job_query_property");
  api.jobSubmit = driver.symbol<decltype(QDMI_job_submit)>("QDMI_job_submit");
  api.jobCancel = driver.symbol<decltype(QDMI_job_cancel)>("QDMI_job_cancel");
  api.jobCheck = driver.symbol<decltype(QDMI_job_check)>("QDMI_job_check");
  api.jobWait = driver.symbol<decltype(QDMI_job_wait)>("QDMI_job_wait");
  api.jobGetResults =
      driver.symbol<decltype(QDMI_job_get_results)>("QDMI_job_get_results");
  api.jobFree = driver.symbol<decltype(QDMI_job_free)>("QDMI_job_free");
  return api;
}

// One config line.
inline std::string configLine(const std::string &library,
                              const std::string &prefix,
                              const std::string &parameters = "") {
  return library + " " + prefix + (parameters.empty() ? "" : " " + parameters) +
         "\n";
}

// A Driver binary loaded with $QDMI_CONF pointing at `config`. Shuts the
// Driver down on destruction if a successful init() was not matched by
// shutdown().
class DriverUnderTest {
public:
  DriverUnderTest(const char *driverPath, const TempConfig &config)
      : env_("QDMI_CONF", config.path().c_str()), module_(driverPath),
        api_(resolveClientApi(module_)) {}
  DriverUnderTest(const DriverUnderTest &) = delete;
  DriverUnderTest &operator=(const DriverUnderTest &) = delete;
  DriverUnderTest(DriverUnderTest &&) = delete;
  DriverUnderTest &operator=(DriverUnderTest &&) = delete;
  ~DriverUnderTest() {
    if (initialized_) {
      api_.driverShutdown();
    }
  }

  int init() {
    const int status = api_.driverInit();
    initialized_ = initialized_ || status == QDMI_SUCCESS;
    return status;
  }
  int shutdown() {
    initialized_ = false;
    return api_.driverShutdown();
  }
  [[nodiscard]] const ClientApi &api() const { return api_; }
  [[nodiscard]] const LoadedModule &module() const { return module_; }

private:
  ScopedEnv env_;
  LoadedModule module_;
  ClientApi api_;
  bool initialized_ = false;
};

// The test-hooks build's exports. Resets them on construction.
class DriverHooks {
public:
  explicit DriverHooks(const LoadedModule &driver)
      : arm_(driver.symbol<void(const char *, int)>(
            "mqss_qdmi_driver_test_arm_checkpoint")),
        logSize_(driver.symbol<std::size_t()>(
            "mqss_qdmi_driver_test_loader_log_size")),
        logEntry_(driver.symbol<const char *(std::size_t)>(
            "mqss_qdmi_driver_test_loader_log_entry")),
        reset_(driver.symbol<void()>("mqss_qdmi_driver_test_reset")) {
    reset_();
  }

  void armCheckpoint(const char *name, int nth) const { arm_(name, nth); }
  void reset() const { reset_(); }
  [[nodiscard]] std::vector<std::string> loaderLog() const {
    std::vector<std::string> log;
    for (std::size_t i = 0; i < logSize_(); ++i) {
      log.emplace_back(logEntry_(i));
    }
    return log;
  }

private:
  void (*arm_)(const char *, int);
  std::size_t (*logSize_)();
  const char *(*logEntry_)(std::size_t);
  void (*reset_)();
};

inline std::size_t countOf(const std::vector<std::string> &entries,
                           const std::string &entry) {
  return static_cast<std::size_t>(
      std::count(entries.begin(), entries.end(), entry));
}

inline std::string loaderEntry(const char *action, const std::string &path,
                               const std::string &prefix) {
  return std::string(action) + " " + path + " " + prefix;
}

// The events that start with `prefix`, in order.
inline std::vector<std::string>
eventsStartingWith(const std::vector<std::string> &events,
                   std::string_view prefix) {
  std::vector<std::string> matching;
  for (const std::string &event : events) {
    if (std::string_view(event).starts_with(prefix)) {
      matching.push_back(event);
    }
  }
  return matching;
}

// The ids of the multicore fixture's "session_free <id>" events, in order.
inline std::vector<int>
freedSessionIds(const std::vector<std::string> &events) {
  std::vector<int> ids;
  for (const std::string &event : eventsStartingWith(events, "session_free ")) {
    ids.push_back(
        std::stoi(event.substr(std::string_view("session_free ").size())));
  }
  return ids;
}

// A client session, freed on destruction. Declare it after the
// DriverUnderTest it uses, so it is destroyed first. Freeing a session that
// driver_shutdown already freed is safe: the Driver ignores it.
class ClientSession {
public:
  explicit ClientSession(const ClientApi &api) : api_(&api) {
    if (api_->sessionAlloc(&session_) != QDMI_SUCCESS) {
      throw std::runtime_error("QDMI_session_alloc failed");
    }
  }
  ClientSession(const ClientSession &) = delete;
  ClientSession &operator=(const ClientSession &) = delete;
  ClientSession(ClientSession &&) = delete;
  ClientSession &operator=(ClientSession &&) = delete;
  ~ClientSession() { free(); }

  [[nodiscard]] QDMI_Session get() const { return session_; }
  [[nodiscard]] int setToken(const std::string &token) const {
    return api_->sessionSetParameter(session_, QDMI_SESSION_PARAMETER_TOKEN,
                                     token.size() + 1, token.c_str());
  }
  [[nodiscard]] int init() const { return api_->sessionInit(session_); }
  // QDMI_SESSION_PROPERTY_DEVICES; empty if the query fails.
  [[nodiscard]] std::vector<QDMI_Device> devices() const {
    std::size_t bytes = 0;
    if (api_->sessionQuerySessionProperty(session_,
                                          QDMI_SESSION_PROPERTY_DEVICES, 0,
                                          nullptr, &bytes) != QDMI_SUCCESS) {
      return {};
    }
    std::vector<QDMI_Device> devices(bytes / sizeof(QDMI_Device));
    if (api_->sessionQuerySessionProperty(
            session_, QDMI_SESSION_PROPERTY_DEVICES, bytes, devices.data(),
            nullptr) != QDMI_SUCCESS) {
      return {};
    }
    return devices;
  }
  void free() {
    if (session_ != nullptr) {
      api_->sessionFree(session_);
      session_ = nullptr;
    }
  }

private:
  const ClientApi *api_;
  QDMI_Session session_ = nullptr;
};

// A Device's QDMI_DEVICE_PROPERTY_NAME, or "" if the query fails.
inline std::string deviceName(const ClientApi &api, QDMI_Device device) {
  std::size_t bytes = 0;
  if (api.deviceQueryDeviceProperty(device, QDMI_DEVICE_PROPERTY_NAME, 0,
                                    nullptr, &bytes) < 0 ||
      bytes == 0) {
    return {};
  }
  std::string name(bytes, '\0');
  if (api.deviceQueryDeviceProperty(device, QDMI_DEVICE_PROPERTY_NAME, bytes,
                                    name.data(), nullptr) < 0) {
    return {};
  }
  name.resize(bytes - 1);
  return name;
}

} // namespace mqss::qdmi_driver::testing
