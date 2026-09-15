/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

namespace mqss::submitter {

/// @brief A feature that is available on some but not all of the QDMI
/// Versions this build supports, probed non-destructively through
/// `Device::supports()`.
enum class Capability {
  /// @brief Re-attaching to a job from its persistent ID
  /// (`QDMI_session_retrieve_job_by_id`, 1.3.3+).
  Reattachment,
  /// @brief Submitting a `BatchJob`-formatted program
  /// (`QDMI_PROGRAM_FORMAT_BATCHJOB`, 1.3.1+).
  BatchJobs,
  /// @brief Reading a job's queue position (`QDMI_JOB_PROPERTY_QUEUEPOSITION`,
  /// 1.3.3+).
  QueuePosition,
  /// @brief Reading a device's queue length
  /// (`QDMI_DEVICE_PROPERTY_QUEUELENGTH`,
  /// 1.3.3+).
  QueueLength,
};

} // namespace mqss::submitter
