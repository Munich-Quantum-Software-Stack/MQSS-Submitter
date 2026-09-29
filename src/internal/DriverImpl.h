/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <internal/AdapterDescriptor.h>
#include <internal/SessionParameters.h>
#include <memory>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Version.h>
#include <optional>
#include <string>
#include <vector>

namespace mqss::submitter::internal {

/// @brief One Device a loaded Driver reported in
/// `QDMI_SESSION_PROPERTY_DEVICES`, discovered once at load time, together
/// with what load-time child discovery decided for it (see
/// `ChildDiscovery.h`). Records never hold a public `Device`:
/// `Device::children()` builds handles on demand, so no ownership cycle
/// forms.
struct DriverDeviceRecord {
  /// @brief The opaque `QDMI_Device` handle.
  void *rawDevice;
  /// @brief `QDMI_DEVICE_PROPERTY_NAME`; empty if the query failed.
  std::string name;
  /// @brief The index of this Device's Parent Device in `devices()`, if an
  /// accepted child list claims it.
  std::optional<std::size_t> parent;
  /// @brief The indices of this Device's Child Devices in `devices()`, in
  /// the Driver's `CHILDDEVICES` order.
  std::vector<std::size_t> children;
  /// @brief Why this Device's child list is unusable, if it is.
  std::optional<Error> childrenError;
  /// Whether this Device definitively accepts the batch format.
  std::optional<bool> batchJobs;
};

/// @brief Resolved `QDMI_device_query_device_property`'s signature shape,
/// identical across every supported Spec Version -- mirrored here
/// rather than including any vendored QDMI header.
using RawDeviceQueryPropertyFn = int (*)(void *device, int prop,
                                         std::size_t size, void *value,
                                         std::size_t *sizeRet);

/// @brief Resolved `QDMI_device_query_operation_property`'s signature shape,
/// identical across every supported Spec Version.
using RawOperationQueryPropertyFn =
    int (*)(void *device, void *operation, std::size_t numSites,
            const void *sites, std::size_t numParams, const double *params,
            int prop, std::size_t size, void *value, std::size_t *sizeRet);

/// @brief Resolved `QDMI_device_query_site_property`'s signature shape,
/// identical across every supported Spec Version.
using RawSiteQueryPropertyFn = int (*)(void *device, void *site, int prop,
                                       std::size_t size, void *value,
                                       std::size_t *sizeRet);

/// @brief Resolved `QDMI_device_create_job`'s signature shape, identical
/// across every supported Spec Version.
using RawDeviceCreateJobFn = int (*)(void *device, void **job);

/// @brief Resolved `QDMI_job_set_parameter`'s signature shape, identical
/// across every supported Spec Version.
using RawJobSetParameterFn = int (*)(void *job, int param, std::size_t size,
                                     const void *value);

/// @brief Resolved `QDMI_job_query_property`'s signature shape, identical
/// across every supported Spec Version.
using RawJobQueryPropertyFn = int (*)(void *job, int prop, std::size_t size,
                                      void *value, std::size_t *sizeRet);

/// @brief Resolved `QDMI_job_submit`'s signature shape, identical across
/// every supported Spec Version.
using RawJobSubmitFn = int (*)(void *job);

/// @brief Resolved `QDMI_job_cancel`'s signature shape, identical across
/// every supported Spec Version.
using RawJobCancelFn = int (*)(void *job);

/// @brief Resolved `QDMI_job_check`'s signature shape, identical across
/// every supported Spec Version.
using RawJobCheckFn = int (*)(void *job, int *status);

/// @brief Resolved `QDMI_job_wait`'s signature shape, identical across
/// every supported Spec Version. `timeout` is in seconds; zero means wait
/// indefinitely.
using RawJobWaitFn = int (*)(void *job, std::size_t timeout);

/// @brief Resolved `QDMI_job_free`'s signature shape, identical across
/// every supported Spec Version.
using RawJobFreeFn = void (*)(void *job);

/// @brief Resolved `QDMI_job_get_results`'s signature shape, identical
/// across every supported Spec Version.
using RawJobGetResultsFn = int (*)(void *job, int result, std::size_t size,
                                   void *data, std::size_t *sizeRet);

/// @brief Resolved `QDMI_session_retrieve_job_by_id`'s signature shape.
/// 1.3.3-only: absent (`nullptr`) on every earlier Spec Version's Driver
/// library, so resolving it never fails Driver load the way a mandated
/// symbol's absence does.
using RawSessionRetrieveJobByIdFn = int (*)(void *device, const char *jobId,
                                            void **job);

/// @brief The real, shared control block behind a loaded QDMI Driver
/// (`Driver.h` forward-declares this; never in a public header). Owns the
/// `dlopen` handle and the Driver's single QDMI_Session, and performs the
/// unload sequence -- `QDMI_session_free`, then
/// `QDMI_driver_shutdown` if present, then `dlclose` -- exactly once, when
/// the last handle sharing this control block is destroyed.
class DriverImpl {
public:
  DriverImpl(const DriverImpl &) = delete;
  DriverImpl &operator=(const DriverImpl &) = delete;
  DriverImpl(DriverImpl &&) = delete;
  DriverImpl &operator=(DriverImpl &&) = delete;
  ~DriverImpl();

  /// @brief Loads the Driver at `path`, or returns the existing
  /// control block for that same canonical path if one is already alive:
  /// the underlying `dlopen`/session-init sequence never runs
  /// twice for one Driver library while any handle derived from an earlier
  /// load still keeps it alive.
  /// @param path Filesystem path to the Driver library.
  /// @param assertedVersion An optional caller-supplied version assertion,
  /// passed through to bootstrap logic.
  /// @param sessionParameters The caller-supplied session parameters,
  /// passed through to bootstrap logic. Ignored when an existing control
  /// block for this canonical path is reused: the Session it already
  /// established is not re-parameterized.
  /// @return The Driver's shared control block, or the `Error` explaining
  /// why it could not be loaded.
  [[nodiscard]] static std::expected<std::shared_ptr<DriverImpl>, Error>
  load(const std::filesystem::path &path,
       std::optional<SpecVersion> assertedVersion = std::nullopt,
       const SessionParameters &sessionParameters = {});

  /// @brief Returns every Device this Driver reported at load time.
  /// @return The Driver's Devices.
  [[nodiscard]] const std::vector<DriverDeviceRecord> &devices() const {
    return devices_;
  }

  /// @brief Returns the first record whose `rawDevice` is `rawDevice`.
  /// @param rawDevice An opaque `QDMI_Device` handle.
  /// @return The record, or `nullptr` if this Driver never reported it.
  [[nodiscard]] const DriverDeviceRecord *
  findRecord(const void *rawDevice) const;

  /// Stores a definitive batch-format answer for a reported Device.
  void storeBatchJobs(const void *rawDevice, bool accepted);

  /// @brief Returns the Spec Version this Driver was matched against.
  /// @return The matched Spec Version.
  [[nodiscard]] const SpecVersion &version() const { return version_; }

  /// @brief Returns this Driver's resolved AdapterDescriptor -- the
  /// version-varying enum values and feature flags its matched SpecVersion's
  /// Adapter reported.
  [[nodiscard]] const AdapterDescriptor &descriptor() const {
    return descriptor_;
  }

  /// @brief Returns the resolved `QDMI_device_query_device_property`,
  /// already validated present at load time, reused by Device property
  /// accessors without re-resolving it.
  [[nodiscard]] RawDeviceQueryPropertyFn deviceQueryDeviceProperty() const {
    return deviceQueryDeviceProperty_;
  }

  /// @brief Returns the resolved `QDMI_device_query_operation_property`,
  /// already validated present at load time.
  [[nodiscard]] RawOperationQueryPropertyFn
  deviceQueryOperationProperty() const {
    return deviceQueryOperationProperty_;
  }

  /// @brief Returns the resolved `QDMI_device_query_site_property`, already
  /// validated present at load time.
  [[nodiscard]] RawSiteQueryPropertyFn deviceQuerySiteProperty() const {
    return deviceQuerySiteProperty_;
  }

  /// @brief Returns the resolved `QDMI_device_create_job`, already
  /// validated present at load time.
  [[nodiscard]] RawDeviceCreateJobFn deviceCreateJob() const {
    return deviceCreateJob_;
  }

  /// @brief Returns the resolved `QDMI_job_set_parameter`, already validated
  /// present at load time.
  [[nodiscard]] RawJobSetParameterFn jobSetParameter() const {
    return jobSetParameter_;
  }

  /// @brief Returns the resolved `QDMI_job_query_property`, already
  /// validated present at load time.
  [[nodiscard]] RawJobQueryPropertyFn jobQueryProperty() const {
    return jobQueryProperty_;
  }

  /// @brief Returns the resolved `QDMI_job_submit`, already validated
  /// present at load time.
  [[nodiscard]] RawJobSubmitFn jobSubmit() const { return jobSubmit_; }

  /// @brief Returns the resolved `QDMI_job_cancel`, already validated
  /// present at load time.
  [[nodiscard]] RawJobCancelFn jobCancel() const { return jobCancel_; }

  /// @brief Returns the resolved `QDMI_job_check`, already validated present
  /// at load time.
  [[nodiscard]] RawJobCheckFn jobCheck() const { return jobCheck_; }

  /// @brief Returns the resolved `QDMI_job_wait`, already validated present
  /// at load time.
  [[nodiscard]] RawJobWaitFn jobWait() const { return jobWait_; }

  /// @brief Returns the resolved `QDMI_job_free`, already validated present
  /// at load time.
  [[nodiscard]] RawJobFreeFn jobFree() const { return jobFree_; }

  /// @brief Returns the resolved `QDMI_job_get_results`, already validated
  /// present at load time.
  [[nodiscard]] RawJobGetResultsFn jobGetResults() const {
    return jobGetResults_;
  }

  /// @brief Returns the resolved `QDMI_session_retrieve_job_by_id`, or
  /// `nullptr` if this Driver's library does not export it (every Spec
  /// Version before 1.3.3).
  [[nodiscard]] RawSessionRetrieveJobByIdFn sessionRetrieveJobById() const {
    return sessionRetrieveJobById_;
  }

private:
  DriverImpl(void *libraryHandle, void *session,
             void (*sessionFree)(void *session), int (*driverShutdown)(),
             SpecVersion version, AdapterDescriptor descriptor,
             std::vector<DriverDeviceRecord> devices,
             RawDeviceQueryPropertyFn deviceQueryDeviceProperty,
             RawOperationQueryPropertyFn deviceQueryOperationProperty,
             RawSiteQueryPropertyFn deviceQuerySiteProperty,
             RawDeviceCreateJobFn deviceCreateJob,
             RawJobSetParameterFn jobSetParameter,
             RawJobQueryPropertyFn jobQueryProperty, RawJobSubmitFn jobSubmit,
             RawJobCancelFn jobCancel, RawJobCheckFn jobCheck,
             RawJobWaitFn jobWait, RawJobFreeFn jobFree,
             RawJobGetResultsFn jobGetResults,
             RawSessionRetrieveJobByIdFn sessionRetrieveJobById);

  void *libraryHandle_;
  void *session_;
  void (*sessionFree_)(void *session);
  /// @brief `QDMI_driver_shutdown`, or `nullptr` if the Driver does not
  /// export it; its absence is never fatal.
  int (*driverShutdown_)();
  SpecVersion version_;
  AdapterDescriptor descriptor_;
  std::vector<DriverDeviceRecord> devices_;
  RawDeviceQueryPropertyFn deviceQueryDeviceProperty_;
  RawOperationQueryPropertyFn deviceQueryOperationProperty_;
  RawSiteQueryPropertyFn deviceQuerySiteProperty_;
  RawDeviceCreateJobFn deviceCreateJob_;
  RawJobSetParameterFn jobSetParameter_;
  RawJobQueryPropertyFn jobQueryProperty_;
  RawJobSubmitFn jobSubmit_;
  RawJobCancelFn jobCancel_;
  RawJobCheckFn jobCheck_;
  RawJobWaitFn jobWait_;
  RawJobFreeFn jobFree_;
  RawJobGetResultsFn jobGetResults_;
  RawSessionRetrieveJobByIdFn sessionRetrieveJobById_;
};

} // namespace mqss::submitter::internal
