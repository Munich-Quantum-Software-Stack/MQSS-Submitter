/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <cstddef>
#include <dlfcn.h>
#include <expected>
#include <filesystem>
#include <format>
#include <internal/AdapterDescriptor.h>
#include <internal/Bootstrap.h>
#include <internal/DriverImpl.h>
#include <internal/SupportedAdapters.h>
#include <memory>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Version.h>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace mqss::submitter::internal {

namespace {

using RawDevice = void *;
using DriverInitFn = int (*)();
using DriverShutdownFn = int (*)();
using SessionQuerySessionPropertyFn = int (*)(void *, int, std::size_t, void *,
                                              std::size_t *);
using DeviceQueryDevicePropertyFn = int (*)(RawDevice, int, std::size_t, void *,
                                            std::size_t *);

// QDMI_SESSION_PROPERTY_DEVICES / QDMI_DEVICE_PROPERTY_NAME, stable across
// every supported Spec Version -- mirrored here, not included from any
// vendored QDMI header. Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int SessionPropertyDevices = 0;
constexpr int DevicePropertyName = 0;

// Process-wide, keyed by canonical path, so the same Driver library
// is never dlopen'd/session-initialized twice while a handle derived from an
// earlier load is still alive. A `weak_ptr` so an unloaded Driver's entry
// naturally goes stale rather than pinning it alive (v1 is
// single-threaded, so a plain, unsynchronized map is sufficient).
std::unordered_map<std::string, std::weak_ptr<DriverImpl>> &driverCache() {
  static std::unordered_map<std::string, std::weak_ptr<DriverImpl>> cache;
  return cache;
}

std::vector<DriverDeviceRecord>
enumerateDevices(void *session, void *sessionQuerySessionPropertyRaw,
                 void *deviceQueryDevicePropertyRaw) {
  // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast) -- these are
  // the same symbols Bootstrap.cpp already resolved and cast; DriverImpl
  // reuses their addresses to enumerate Devices without re-resolving them.
  const auto sessionQuerySessionProperty =
      reinterpret_cast<SessionQuerySessionPropertyFn>(
          sessionQuerySessionPropertyRaw);
  const auto deviceQueryDeviceProperty =
      reinterpret_cast<DeviceQueryDevicePropertyFn>(
          deviceQueryDevicePropertyRaw);
  // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)

  std::size_t deviceBytes = 0;
  sessionQuerySessionProperty(session, SessionPropertyDevices, 0, nullptr,
                              &deviceBytes);
  std::vector<RawDevice> rawDevices(deviceBytes / sizeof(RawDevice));
  sessionQuerySessionProperty(session, SessionPropertyDevices, deviceBytes,
                              static_cast<void *>(rawDevices.data()), nullptr);

  std::vector<DriverDeviceRecord> devices;
  devices.reserve(rawDevices.size());
  for (RawDevice raw : rawDevices) {
    std::size_t nameBytes = 0;
    deviceQueryDeviceProperty(raw, DevicePropertyName, 0, nullptr, &nameBytes);
    std::string name(nameBytes > 0 ? nameBytes - 1 : 0, '\0');
    deviceQueryDeviceProperty(raw, DevicePropertyName, nameBytes, name.data(),
                              nullptr);
    devices.push_back(
        DriverDeviceRecord{.rawDevice = raw, .name = std::move(name)});
  }
  return devices;
}

std::string cacheKeyFor(const std::filesystem::path &path) {
  std::error_code canonError;
  const auto canonicalPath = std::filesystem::canonical(path, canonError);
  return canonError ? path.string() : canonicalPath.string();
}

// Unwinds exactly the load-time resources `DriverImpl::load` has actually
// acquired so far, in the same order `DriverImpl`'s own destructor uses
// (session_free, then driver_shutdown if resolved, then dlclose) --
// armed incrementally as each resource is acquired, and disarmed once the
// resulting `DriverImpl` takes over owning them.
class LoadGuard {
public:
  explicit LoadGuard(void *libraryHandle) : libraryHandle_(libraryHandle) {}
  LoadGuard(const LoadGuard &) = delete;
  LoadGuard &operator=(const LoadGuard &) = delete;
  LoadGuard(LoadGuard &&) = delete;
  LoadGuard &operator=(LoadGuard &&) = delete;
  ~LoadGuard() {
    if (!armed_) {
      return;
    }
    if (sessionFree_ != nullptr) {
      sessionFree_(session_);
    }
    if (driverShutdown_ != nullptr) {
      driverShutdown_();
    }
    dlclose(libraryHandle_);
  }

  void armSessionFree(void (*sessionFree)(void *session), void *session) {
    sessionFree_ = sessionFree;
    session_ = session;
  }
  void armDriverShutdown(DriverShutdownFn driverShutdown) {
    driverShutdown_ = driverShutdown;
  }
  void disarm() { armed_ = false; }

private:
  bool armed_ = true;
  void *libraryHandle_;
  void (*sessionFree_)(void *session) = nullptr;
  void *session_ = nullptr;
  DriverShutdownFn driverShutdown_ = nullptr;
};

} // namespace

DriverImpl::DriverImpl(
    void *libraryHandle, void *session, void (*sessionFree)(void *session),
    int (*driverShutdown)(), SpecVersion version, AdapterDescriptor descriptor,
    std::vector<DriverDeviceRecord> devices,
    RawDeviceQueryPropertyFn deviceQueryDeviceProperty,
    RawOperationQueryPropertyFn deviceQueryOperationProperty,
    RawSiteQueryPropertyFn deviceQuerySiteProperty,
    RawDeviceCreateJobFn deviceCreateJob, RawJobSetParameterFn jobSetParameter,
    RawJobQueryPropertyFn jobQueryProperty, RawJobSubmitFn jobSubmit,
    RawJobCancelFn jobCancel, RawJobCheckFn jobCheck, RawJobWaitFn jobWait,
    RawJobFreeFn jobFree, RawJobGetResultsFn jobGetResults,
    RawSessionRetrieveJobByIdFn sessionRetrieveJobById)
    : libraryHandle_(libraryHandle), session_(session),
      sessionFree_(sessionFree), driverShutdown_(driverShutdown),
      version_(version), descriptor_(descriptor), devices_(std::move(devices)),
      deviceQueryDeviceProperty_(deviceQueryDeviceProperty),
      deviceQueryOperationProperty_(deviceQueryOperationProperty),
      deviceQuerySiteProperty_(deviceQuerySiteProperty),
      deviceCreateJob_(deviceCreateJob), jobSetParameter_(jobSetParameter),
      jobQueryProperty_(jobQueryProperty), jobSubmit_(jobSubmit),
      jobCancel_(jobCancel), jobCheck_(jobCheck), jobWait_(jobWait),
      jobFree_(jobFree), jobGetResults_(jobGetResults),
      sessionRetrieveJobById_(sessionRetrieveJobById) {}

DriverImpl::~DriverImpl() {
  // Session_free, then shutdown-if-present, then dlclose -- in that
  // exact order.
  sessionFree_(session_);
  if (driverShutdown_ != nullptr) {
    driverShutdown_();
  }
  dlclose(libraryHandle_);
}

std::expected<std::shared_ptr<DriverImpl>, Error>
DriverImpl::load(const std::filesystem::path &path,
                 std::optional<SpecVersion> assertedVersion,
                 const SessionParameters &sessionParameters) {
  if (!std::filesystem::exists(path)) {
    return std::unexpected(Error{ErrorCode::LibNotFound,
                                 "driver library not found: " + path.string()});
  }

  const std::string cacheKey = cacheKeyFor(path);
  auto &cache = driverCache();
  if (const auto it = cache.find(cacheKey); it != cache.end()) {
    if (auto existing = it->second.lock()) {
      return existing;
    }
  }

  void *handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL); // NOLINT
  if (handle == nullptr) {
    const char *reason = dlerror();
    return std::unexpected(Error{
        ErrorCode::InvalidArgument,
        std::format("not a loadable Driver library: {} ({})", path.string(),
                    reason != nullptr ? reason : "unknown reason")});
  }

  LoadGuard guard(handle);

  const auto resolve = [handle](std::string_view name) -> void * {
    return dlsym(handle, std::string(name).c_str()); // NOLINT
  };

  // Not part of the QDMI Spec, but the real vendored
  // example Driver requires it to run before any session call can see any
  // Devices at all -- it is what actually reads $QDMI_CONF.
  void *driverInitRaw = resolve("QDMI_driver_init");
  if (driverInitRaw != nullptr) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto driverInit = reinterpret_cast<DriverInitFn>(driverInitRaw);
    if (driverInit() != 0) {
      return std::unexpected(
          Error{ErrorCode::Fatal, "QDMI_driver_init failed: " + path.string()});
    }
    // driver_init succeeded: driver_shutdown becomes our responsibility on
    // any subsequent failure, not just on a successful load.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    guard.armDriverShutdown(
        reinterpret_cast<DriverShutdownFn>(resolve("QDMI_driver_shutdown")));
  }

  auto bootstrapResult =
      establishSpecVersion(resolve, assertedVersion, sessionParameters);
  if (!bootstrapResult) {
    return std::unexpected(bootstrapResult.error());
  }

  guard.armSessionFree(bootstrapResult->sessionFree, bootstrapResult->session);

  DriverShutdownFn driverShutdown = nullptr;
  if (bootstrapResult->hasDriverLifecycleHooks) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    driverShutdown =
        reinterpret_cast<DriverShutdownFn>(resolve("QDMI_driver_shutdown"));
  }

  const auto descriptorResult =
      SupportedAdapterRegistry.resolve(bootstrapResult->version);
  if (!descriptorResult) {
    return std::unexpected(descriptorResult.error());
  }

  // Outside the frozen bootstrap
  // subset: resolved here, once, and reused by every later Device/Site/
  // Operation property accessor without re-resolving it.
  const auto failMandatedSymbol =
      [&](std::string_view symbol) -> std::unexpected<Error> {
    return std::unexpected(
        Error{ErrorCode::NotFound,
              std::format("mandated symbol not resolvable: {}", symbol)});
  };

  void *deviceQueryOperationPropertyRaw =
      resolve("QDMI_device_query_operation_property");
  if (deviceQueryOperationPropertyRaw == nullptr) {
    return failMandatedSymbol("QDMI_device_query_operation_property");
  }
  void *deviceQuerySitePropertyRaw = resolve("QDMI_device_query_site_property");
  if (deviceQuerySitePropertyRaw == nullptr) {
    return failMandatedSymbol("QDMI_device_query_site_property");
  }
  void *deviceCreateJobRaw = resolve("QDMI_device_create_job");
  if (deviceCreateJobRaw == nullptr) {
    return failMandatedSymbol("QDMI_device_create_job");
  }
  void *jobSetParameterRaw = resolve("QDMI_job_set_parameter");
  if (jobSetParameterRaw == nullptr) {
    return failMandatedSymbol("QDMI_job_set_parameter");
  }
  void *jobQueryPropertyRaw = resolve("QDMI_job_query_property");
  if (jobQueryPropertyRaw == nullptr) {
    return failMandatedSymbol("QDMI_job_query_property");
  }
  void *jobSubmitRaw = resolve("QDMI_job_submit");
  if (jobSubmitRaw == nullptr) {
    return failMandatedSymbol("QDMI_job_submit");
  }
  void *jobCancelRaw = resolve("QDMI_job_cancel");
  if (jobCancelRaw == nullptr) {
    return failMandatedSymbol("QDMI_job_cancel");
  }
  void *jobCheckRaw = resolve("QDMI_job_check");
  if (jobCheckRaw == nullptr) {
    return failMandatedSymbol("QDMI_job_check");
  }
  void *jobWaitRaw = resolve("QDMI_job_wait");
  if (jobWaitRaw == nullptr) {
    return failMandatedSymbol("QDMI_job_wait");
  }
  void *jobFreeRaw = resolve("QDMI_job_free");
  if (jobFreeRaw == nullptr) {
    return failMandatedSymbol("QDMI_job_free");
  }
  void *jobGetResultsRaw = resolve("QDMI_job_get_results");
  if (jobGetResultsRaw == nullptr) {
    return failMandatedSymbol("QDMI_job_get_results");
  }
  // 1.3.3-only: resolved best-effort, never fails load when
  // absent -- callers gate on `version()` before ever dereferencing this,
  // the same pattern `queuePosition()`/`queueLength()` already use.
  void *sessionRetrieveJobByIdRaw = resolve("QDMI_session_retrieve_job_by_id");

  auto devices = enumerateDevices(bootstrapResult->session,
                                  bootstrapResult->sessionQuerySessionProperty,
                                  bootstrapResult->deviceQueryDeviceProperty);

  // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto deviceQueryDeviceProperty =
      reinterpret_cast<RawDeviceQueryPropertyFn>(
          bootstrapResult->deviceQueryDeviceProperty);
  const auto deviceQueryOperationProperty =
      reinterpret_cast<RawOperationQueryPropertyFn>(
          deviceQueryOperationPropertyRaw);
  const auto deviceQuerySiteProperty =
      reinterpret_cast<RawSiteQueryPropertyFn>(deviceQuerySitePropertyRaw);
  const auto deviceCreateJob =
      reinterpret_cast<RawDeviceCreateJobFn>(deviceCreateJobRaw);
  const auto jobSetParameter =
      reinterpret_cast<RawJobSetParameterFn>(jobSetParameterRaw);
  const auto jobQueryProperty =
      reinterpret_cast<RawJobQueryPropertyFn>(jobQueryPropertyRaw);
  const auto jobSubmit = reinterpret_cast<RawJobSubmitFn>(jobSubmitRaw);
  const auto jobCancel = reinterpret_cast<RawJobCancelFn>(jobCancelRaw);
  const auto jobCheck = reinterpret_cast<RawJobCheckFn>(jobCheckRaw);
  const auto jobWait = reinterpret_cast<RawJobWaitFn>(jobWaitRaw);
  const auto jobFree = reinterpret_cast<RawJobFreeFn>(jobFreeRaw);
  const auto jobGetResults =
      reinterpret_cast<RawJobGetResultsFn>(jobGetResultsRaw);
  const auto sessionRetrieveJobById =
      reinterpret_cast<RawSessionRetrieveJobByIdFn>(sessionRetrieveJobByIdRaw);
  // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)

  // NOLINTNEXTLINE(modernize-make-shared) -- the constructor is private.
  auto impl = std::shared_ptr<DriverImpl>(new DriverImpl(
      handle, bootstrapResult->session, bootstrapResult->sessionFree,
      driverShutdown, bootstrapResult->version, *descriptorResult,
      std::move(devices), deviceQueryDeviceProperty,
      deviceQueryOperationProperty, deviceQuerySiteProperty, deviceCreateJob,
      jobSetParameter, jobQueryProperty, jobSubmit, jobCancel, jobCheck,
      jobWait, jobFree, jobGetResults, sessionRetrieveJobById));
  guard.disarm();
  cache[cacheKey] = impl;
  return impl;
}

} // namespace mqss::submitter::internal
