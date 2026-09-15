/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

namespace mqss::submitter::internal {

/// @brief The semantic type of the handles `QDMI_DEVICE_PROPERTY_CHILDDEVICES`
/// returns -- indistinguishable by any client-visible symbol or signature;
/// known only from which exact SpecVersion matched.
enum class ChildDeviceHandleKind {
  /// @brief No child devices exist for this Spec Version's driver Devices.
  NotSupported,
  /// @brief The returned handles are full `QDMI_Device` handles (1.3.1).
  FullDevice,
  /// @brief The returned handles may only be passed back as the
  /// `QDMI_DEVICE_SESSION_PARAMETER_CHILDDEVICE` session parameter (1.3.2+).
  SessionParameterOnly,
};

/// @brief Everything about one Spec Version's Adapter that varies in
/// presence or value -- never the enumerators confirmed stable across
/// every supported version, which stay as shared constants at their
/// call sites. Built once per Spec Version by that version's
/// `describeAdapter_*()` factory (see `internal/adapters/AdapterFactories.h`)
/// and stored on `DriverImpl` after `SupportedAdapterRegistry.resolve()`.
struct AdapterDescriptor {
  /// @brief Whether `QDMI_DEVICE_PROPERTY_QUEUELENGTH` exists (1.3.3+).
  bool hasQueueLength = false;
  /// @brief The raw `QDMI_DEVICE_PROPERTY_QUEUELENGTH` value, when present.
  int devicePropertyQueueLength = -1;

  /// @brief Whether `QDMI_JOB_PROPERTY_QUEUEPOSITION` exists (1.3.3+).
  bool hasQueuePosition = false;
  /// @brief The raw `QDMI_JOB_PROPERTY_QUEUEPOSITION` value, when present.
  int jobPropertyQueuePosition = -1;

  /// @brief Whether `QDMI_PROGRAM_FORMAT_BATCHJOB` exists (1.3.1+).
  bool hasBatchJobs = false;
  /// @brief The raw `QDMI_PROGRAM_FORMAT_BATCHJOB` value, when present.
  int programFormatBatchJob = -1;

  /// @brief The semantic type of child-device handles on this Spec Version.
  ChildDeviceHandleKind childDeviceHandleKind =
      ChildDeviceHandleKind::NotSupported;

  /// @brief Whether `QDMI_session_retrieve_job_by_id` exists in this Spec
  /// Version's header (1.3.3+). Independent of whether a particular loaded
  /// Driver actually exports it -- `DriverImpl::sessionRetrieveJobById()`'s
  /// existing nullptr-on-dlsym-failure check still gates the real call.
  bool hasReattachment = false;

  friend bool operator==(const AdapterDescriptor &,
                         const AdapterDescriptor &) = default;
};

} // namespace mqss::submitter::internal
