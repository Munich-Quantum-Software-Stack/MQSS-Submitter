/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

namespace mqss::submitter {

/// @brief A feature that is available on some but not all of the QDMI Spec
/// Versions this build supports, probed non-destructively through
/// `Device::supports()`.
enum class Capability {
  /// @brief Re-attaching to a Job from its persistent ID
  /// (`QDMI_session_retrieve_job_by_id`, 1.3.3+).
  Reattachment,
  /// @brief Whether the Device accepts the batch Job format (1.3.1+).
  /// False if it refuses or no definitive answer is available. The check may
  /// create and free an unsubmitted Job; a definitive answer is cached for
  /// the loaded Driver. True does not guarantee a given batch will submit.
  BatchJobs,
  /// @brief Reading a Job's queue position (`QDMI_JOB_PROPERTY_QUEUEPOSITION`,
  /// 1.3.3+).
  QueuePosition,
  /// @brief Reading a Device's queue length
  /// (`QDMI_DEVICE_PROPERTY_QUEUELENGTH`, 1.3.3+).
  QueueLength,
};

} // namespace mqss::submitter
