/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Driver.h>
#include <mqss/submitter/Error.h>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mqss::submitter {

class Device;

namespace internal {
struct RawJob;
struct JobPlacement;
} // namespace internal

/// @brief A Job's measurement outcome counts: each observed classical
/// bitstring mapped to how many shots produced it
/// (`QDMI_JOB_RESULT_HIST_KEYS`/`HIST_VALUES`). QDMI reports these as two
/// parallel arrays; callers only ever see this map.
using Counts = std::unordered_map<std::string, std::uint64_t>;

/// @brief A Job's lifecycle state, mirroring QDMI's Job status values.
enum class JobStatus {
  Created,
  Submitted,
  Queued,
  Running,
  Done,
  Canceled,
  /// @brief The Job ended with an error in its lifecycle
  /// (`QDMI_JOB_STATUS_FAILED`); it has no results.
  Failed,
};

/// @brief Everything needed to create and submit a Job in one call
/// (`Device::createJob(const JobRequest&)`/`Device::submitJob`). The same
/// values the staged flow (`createJob()` -> `setPayload()` ->
/// `setNumShots()` -> `submit()`) would set individually.
struct JobRequest {
  /// @brief The Payload's format. `CIRCUIT_FORMAT_BATCHJOB` is refused with
  /// `ErrorCode::InvalidArgument`; build a batch Job with
  /// `Device::createBatchJob` instead.
  mqss::protocol::v1::CircuitFormat format;
  /// @brief The opaque Payload bytes.
  /// Textual Payloads are NUL-terminated when set on the Job, as described
  /// in `Job::setPayload`.
  std::vector<std::byte> payload;
  /// @brief The number of shots to execute
  /// (`QDMI_JOB_PARAMETER_SHOTSNUM`).
  std::uint64_t numShots = 0;
};

/// @brief How `Device::submitJob` ran a Job.
// NOLINTNEXTLINE(performance-enum-size) -- the approved public enum uses the
// default underlying type.
enum class Workflow { Standalone, ChildStandalone, ChildBatch };

/// @brief A move-only, RAII handle to a Job created on a Device. Keeps the
/// owning Driver alive for as long as it exists. Freeing the handle on
/// destruction (`QDMI_job_free`) does not necessarily cancel or delete the
/// remote Job; that behavior is Device-specific.
class Job {
public:
  Job(const Job &) = delete;
  Job &operator=(const Job &) = delete;
  Job(Job &&other) noexcept;
  Job &operator=(Job &&other) noexcept;
  ~Job();

  /// @brief Returns the Job's persistent ID (`QDMI_JOB_PROPERTY_ID`).
  /// @return The persistent Job ID, or the `Error` explaining why it could
  /// not be read.
  [[nodiscard]] std::expected<std::string, Error> id() const;

  /// @brief Sets the Job's Payload format and Payload bytes
  /// (`QDMI_JOB_PARAMETER_PROGRAMFORMAT`/`PROGRAM`).
  /// Nonempty textual Payloads are NUL-terminated before being passed to
  /// the Driver. A terminating NUL is appended only if missing.
  /// Empty and non-textual Payloads are passed through unchanged.
  /// A Payload update makes the Job ready for `submit()` only once the
  /// Driver accepted both the format and the bytes. A refusal made without
  /// any Driver call leaves readiness as it was.
  /// @param format The Payload's format.
  /// @param payload The opaque Payload bytes.
  /// @return Success, or the `Error` explaining why the Payload could not be
  /// set. A re-attached Job (`Device::retrieveJob`) always fails with
  /// `ErrorCode::BadState` here: QDMI forbids setting parameters on a
  /// retrieved Job, so this library refuses the call before reaching QDMI.
  /// Otherwise `mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB` fails with
  /// `ErrorCode::InvalidArgument`, without any Driver call: a batch Payload
  /// is a list of Job handles, which only `Device::createBatchJob` builds.
  [[nodiscard]] std::expected<void, Error>
  setPayload(mqss::protocol::v1::CircuitFormat format,
             const std::vector<std::byte> &payload);

  /// @brief Sets the number of shots to execute
  /// (`QDMI_JOB_PARAMETER_SHOTSNUM`).
  /// @param numShots The number of shots to execute.
  /// @return Success, or the `Error` explaining why the shot count could
  /// not be set. A re-attached Job fails with `ErrorCode::BadState`, for the
  /// same reason as `setPayload`.
  [[nodiscard]] std::expected<void, Error> setNumShots(std::uint64_t numShots);

  /// @brief Submits the Job to its Device, returning as soon as the Device
  /// accepts it, without waiting for execution.
  /// @return Success, or the `Error` explaining why submission failed. A
  /// re-attached Job fails with `ErrorCode::BadState`. So does, without a
  /// Driver call, a Job whose Payload is unset or whose latest update failed
  /// at the Driver. An accepted empty Payload counts as set.
  [[nodiscard]] std::expected<void, Error> submit();

  /// @brief The workflow run by `Device::submitJob`, if this Job came from it.
  [[nodiscard]] std::optional<Workflow> workflow() const { return workflow_; }

  /// @brief Non-destructively checks the Job's current status
  /// (`QDMI_job_check`).
  /// @return The Job's current status, or the `Error` explaining why it
  /// could not be read.
  [[nodiscard]] std::expected<JobStatus, Error> status() const;

  /// @brief Cancels the Job.
  /// @return Success, or the `Error` explaining why cancellation failed.
  [[nodiscard]] std::expected<void, Error> cancel();

  /// @brief Waits for the Job to reach `Done`, `Canceled` or `Failed`, via
  /// QDMI's own native blocking wait (`QDMI_job_wait`); there is no
  /// client-side polling. A `timeout` of zero blocks indefinitely, matching
  /// QDMI's zero-means-infinite convention. The library does no locking and
  /// must be called from one thread at a time, so no other call, including
  /// one on a different Job of the same Driver, can run until this one
  /// returns: for up to `timeout`, or indefinitely if `timeout` is zero. This
  /// is a deliberate tradeoff of isolation for simplicity; to keep other Jobs
  /// responsive, use finite timeouts or poll `status()`.
  /// @param timeout The maximum time to wait, or zero to wait indefinitely.
  /// Must not be negative.
  /// @return The Job's final status (`Done`, `Canceled` or `Failed`), or
  /// `ErrorCode::Timeout` if `timeout` was nonzero and elapsed first, or
  /// another `Error` explaining why the wait failed.
  [[nodiscard]] std::expected<JobStatus, Error>
  wait(std::chrono::seconds timeout);

  /// @brief Returns the number of Jobs ahead of this one in its queue
  /// (`QDMI_JOB_PROPERTY_QUEUEPOSITION`). Only present on QDMI 1.3.3;
  /// reports `ErrorCode::NotSupported` on every other Spec Version.
  /// QDMI mandates that this query refreshes the Job's status first, and
  /// fails with `ErrorCode::BadState` unless the refreshed status is
  /// `Queued`.
  /// @return The queue position, or the `Error` explaining why it could not
  /// be read.
  [[nodiscard]] std::expected<std::uint64_t, Error> queuePosition() const;

  /// @brief Returns the Job's echoed Payload format
  /// (`QDMI_JOB_PROPERTY_PROGRAMFORMAT`).
  /// @return The Payload format, or the `Error` explaining why it could not
  /// be read.
  [[nodiscard]] std::expected<mqss::protocol::v1::CircuitFormat, Error>
  payloadFormat() const;

  /// @brief Returns the Job's echoed Payload bytes
  /// (`QDMI_JOB_PROPERTY_PROGRAM`).
  /// @return The Payload bytes, or the `Error` explaining why they could not
  /// be read.
  [[nodiscard]] std::expected<std::vector<std::byte>, Error> payload() const;

  /// @brief Returns the Job's echoed shot count
  /// (`QDMI_JOB_PROPERTY_SHOTSNUM`).
  /// @return The shot count, or the `Error` explaining why it could not be
  /// read.
  [[nodiscard]] std::expected<std::uint64_t, Error> numShots() const;

  /// @brief Returns the Job's measurement outcome counts
  /// (`QDMI_JOB_RESULT_HIST_KEYS`/`HIST_VALUES`).
  /// @return The counts, or the `Error` explaining why they could not be
  /// read -- e.g. the Job has not reached `Done`, or was canceled.
  [[nodiscard]] std::expected<Counts, Error> counts() const;

  /// @brief Returns the Job's per-shot measurement outcomes
  /// (`QDMI_JOB_RESULT_SHOTS`), in execution order.
  /// @return One outcome per shot, or the `Error` explaining why they could
  /// not be read.
  [[nodiscard]] std::expected<std::vector<std::string>, Error> shots() const;

  /// @brief Dense statevector (`QDMI_JOB_RESULT_STATEVECTOR_DENSE`). Not
  /// implemented: always fails with `ErrorCode::NotSupported` without
  /// calling into QDMI, whatever the Device or Driver supports.
  /// @return Always `ErrorCode::NotSupported` in this build.
  [[nodiscard]] std::expected<std::vector<std::complex<double>>, Error>
  denseStatevector() const;

  /// @brief Dense probabilities (`QDMI_JOB_RESULT_PROBABILITIES_DENSE`).
  /// Not implemented, like `denseStatevector`.
  /// @return Always `ErrorCode::NotSupported` in this build.
  [[nodiscard]] std::expected<std::vector<double>, Error>
  denseProbabilities() const;

  /// @brief Sparse statevector (`QDMI_JOB_RESULT_STATEVECTOR_SPARSE_KEYS`/
  /// `_VALUES`). Not implemented, like `denseStatevector`.
  /// @return Always `ErrorCode::NotSupported` in this build.
  [[nodiscard]] std::expected<
      std::unordered_map<std::string, std::complex<double>>, Error>
  sparseStatevector() const;

  /// @brief Sparse probabilities
  /// (`QDMI_JOB_RESULT_PROBABILITIES_SPARSE_KEYS`/`_VALUES`). Not
  /// implemented, like `denseStatevector`.
  /// @return Always `ErrorCode::NotSupported` in this build.
  [[nodiscard]] std::expected<std::unordered_map<std::string, double>, Error>
  sparseProbabilities() const;

private:
  friend class Device;
  friend struct internal::JobPlacement;

  /// @brief Constructs a Job handle sharing ownership of its Driver's
  /// control block.
  /// @param rawJob The opaque `QDMI_Job` handle this Job wraps.
  /// @param driver The owning Driver's shared control block.
  /// @param retrieved Whether this handle was obtained via re-attachment
  /// (`Device::retrieveJob`) rather than freshly created; a retrieved Job
  /// refuses `setPayload`/`setNumShots`/`submit`.
  Job(internal::RawJob *rawJob, std::shared_ptr<internal::DriverImpl> driver,
      bool retrieved = false)
      : rawJob_(rawJob), driver_(std::move(driver)), retrieved_(retrieved) {}

  /// @brief Frees the batch Job first, then its member, if still owned.
  void freeRawJob() noexcept;

  /// @brief Sets the raw Payload format and clears readiness first.
  /// @param rawFormat The QDMI program format enumerator to send.
  /// @return Success, or the Driver's error.
  [[nodiscard]] std::expected<void, Error> setRawFormat(int rawFormat);

  /// @brief Sets the raw Payload bytes and marks the Job ready on success.
  /// Call only after `setRawFormat` succeeds.
  /// @param payload The Payload bytes.
  /// @return Success, or the Driver's error.
  [[nodiscard]] std::expected<void, Error>
  setRawProgram(const std::vector<std::byte> &payload);

  /// @brief Sets the raw format and Payload in order. Shared by
  /// `setPayload` and `Device::createBatchJob`.
  /// @param rawFormat The QDMI program format enumerator to send.
  /// @param payload The Payload bytes.
  /// @return Success, or the `Error` explaining why the Driver refused.
  [[nodiscard]] std::expected<void, Error>
  setRawPayload(int rawFormat, const std::vector<std::byte> &payload);

  [[nodiscard]] internal::RawJob *controlJob() const {
    return batchRawJob_ != nullptr ? batchRawJob_ : rawJob_;
  }
  static Job childBatch(Job &member, Job &batch) noexcept;
  [[nodiscard]] std::expected<void, Error> submitControlJob();

  internal::RawJob *rawJob_;
  // NOLINTNEXTLINE(readability-identifier-naming) -- the approved internal pair
  // uses this name.
  internal::RawJob *batchRawJob_ = nullptr;
  std::shared_ptr<internal::DriverImpl> driver_;
  bool retrieved_;
  // True only for a job allocated by a device advertising the draft marker.
  bool pulseDraft_ = false;
  // NOLINTNEXTLINE(readability-identifier-naming) -- readiness follows the
  // existing private member style.
  bool ready_ = false;
  // NOLINTNEXTLINE(readability-identifier-naming) -- the approved internal
  // workflow field uses this name.
  std::optional<Workflow> workflow_;
};

} // namespace mqss::submitter
