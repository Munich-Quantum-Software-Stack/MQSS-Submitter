/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

namespace mqss::submitter::internal {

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

  /// @brief Whether `QDMI_DEVICE_PROPERTY_CHILDDEVICES` exists (1.3.1+).
  /// What a Driver returns for it is not defined by QDMI's client
  /// interface; `DriverImpl` accepts a list only if it follows the Child
  /// Device rule (see `internal/ChildDiscovery.h`).
  bool hasChildDevices = false;
  /// @brief The raw `QDMI_DEVICE_PROPERTY_CHILDDEVICES` value, when present.
  int devicePropertyChildDevices = -1;

  /// @brief Whether `QDMI_session_retrieve_job_by_id` exists in this Spec
  /// Version's header (1.3.3+). A loaded Driver may still not export it;
  /// `DriverImpl::sessionRetrieveJobById()` is then `nullptr` and no call is
  /// made.
  bool hasReattachment = false;

  friend bool operator==(const AdapterDescriptor &,
                         const AdapterDescriptor &) = default;
};

} // namespace mqss::submitter::internal
