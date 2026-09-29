/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstddef>
#include <expected>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <mqss/submitter/Placement.h>
#include <optional>
#include <string>

namespace mqss::submitter::internal {

/// @brief Where `Device::submitJob` runs a Job, and whether a Device accepts
/// the batch format. A friend of `Device`, `Job` and `Placement`, so the
/// public classes hold no placement logic of their own.
struct JobPlacement {
  /// @brief `Device::supports(Capability::BatchJobs)`: false before 1.3.1;
  /// otherwise the cached answer, or else the check -- create a Job, set
  /// `PROGRAMFORMAT` = `BATCHJOB`, free the Job, never submitting it -- whose
  /// definitive answer is cached.
  [[nodiscard]] static bool supportsBatchJobs(const Device &device);

  /// @brief `Device::submitJob(request, placement)`: refuses the batch
  /// format, then runs the attempts `placement` allows on `device` until one
  /// submits.
  [[nodiscard]] static std::expected<Job, Error>
  submit(const Device &device, const JobRequest &request,
         const Placement &placement);

private:
  /// @brief Why one attempt failed: its error, the stage that failed, and
  /// whether the Device may have accepted the Job anyway -- a submit error
  /// other than a definitive refusal -- which stops the chain.
  struct AttemptFailure {
    Error error;
    std::string stage;
    bool uncertain = false;
  };
  using Attempt = std::expected<Job, AttemptFailure>;

  /// @brief A failure before the submit call: nothing was submitted.
  [[nodiscard]] static AttemptFailure beforeSubmit(Error error,
                                                   std::string stage);

  /// @brief A failed submit call: uncertain unless `NotSupported`,
  /// `InvalidArgument` or `NotImplemented`.
  [[nodiscard]] static AttemptFailure atSubmit(Error error);

  /// @brief Caches the Device's answer to `PROGRAMFORMAT` = `BATCHJOB`:
  /// accepted is `true`; `NotSupported` or `InvalidArgument` is `false`;
  /// any other failure may pass and is not cached.
  static void rememberBatchAnswer(const Device &device,
                                  const std::expected<void, Error> &answer);

  /// @brief A handle to the Device at `index` in the Driver's records.
  [[nodiscard]] static Device childAt(const Device &parent, std::size_t index);

  /// @brief The `InvalidArgument` for `On(x)` where `x` is not one of
  /// `parent`'s Child Devices.
  [[nodiscard]] static Error
  notAChild(const Device &parent, const Placement &placement,
            const std::optional<Error> &childrenError);

  /// @brief `ChildBatch` (unless the cache rules it out), `ChildStandalone`
  /// on `child`, then, if `withStandalone`, `Standalone` on `parent`.
  [[nodiscard]] static std::expected<Job, Error>
  runChain(const Device &parent, const Device &child, const JobRequest &request,
           bool withStandalone);

  /// @brief `createJob(request)` on `target`, then `submit()`.
  [[nodiscard]] static Attempt
  runSingle(const Device &target, const JobRequest &request, Workflow workflow);

  /// @brief A batch Job on `parent` holding a member Job on `child`, then
  /// the batch Job's submit.
  [[nodiscard]] static Attempt runChildBatch(const Device &parent,
                                             const Device &child,
                                             const JobRequest &request);
};

} // namespace mqss::submitter::internal
