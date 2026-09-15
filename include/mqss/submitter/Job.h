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
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mqss::submitter {

class Device;

namespace internal {
struct RawJob;
} // namespace internal

/// @brief A Job's measurement outcome counts: each observed classical
/// bitstring mapped to how many Shots produced it
/// (`QDMI_JOB_RESULT_HIST_KEYS`/`HIST_VALUES`). QDMI's two parallel
/// arrays never reach callers as such -- this is the one map they are
/// assembled into.
using Counts = std::unordered_map<std::string, std::uint64_t>;

/// @brief A Job's lifecycle state. Plain `mqss::submitter` enum:
/// counterpart models QDMI's job lifecycle.
enum class JobStatus {
  Created,
  Submitted,
  Queued,
  Running,
  Done,
  Canceled,
};

/// @brief Everything needed to create and submit a Job in one call
/// (`Device::createJob(const JobRequest&)`/`Device::submitJob`). The same
/// values the staged flow (`createJob()` -> `setPayload()` ->
/// `setNumShots()` -> `submit()`) would set individually.
struct JobRequest {
  /// @brief The Payload's format.
  mqss::protocol::v1::CircuitFormat format;
  /// @brief The opaque Payload bytes.
  std::vector<std::byte> payload;
  /// @brief The number of shots to execute
  /// (`QDMI_JOB_PARAMETER_SHOTSNUM`).
  std::uint64_t numShots = 0;
};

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

  /// @brief Sets the Job's program format and program bytes
  /// (`QDMI_JOB_PARAMETER_PROGRAMFORMAT`/`PROGRAM`), both opaque and never
  /// parsed.
  /// @param format The program's format.
  /// @param payload The opaque program bytes.
  /// @return Success, or the `Error` explaining why the payload could not be
  /// set. A re-attached Job (`Device::retrieveJob`) always fails
  /// with `ErrorCode::BadState` here -- QDMI forbids setting parameters on
  /// a retrieved Job, and this is refused locally, before any QDMI call, so
  /// the failure is a deliberate domain error rather than a passed-through
  /// `BadState` from QDMI.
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
  /// re-attached Job fails with `ErrorCode::BadState` -- QDMI forbids
  /// submitting a retrieved Job again.
  [[nodiscard]] std::expected<void, Error> submit();

  /// @brief Non-destructively checks the Job's current status
  /// (`QDMI_JOB_PROPERTY` via `QDMI_job_check`).
  /// @return The Job's current status, or the `Error` explaining why it
  /// could not be read.
  [[nodiscard]] std::expected<JobStatus, Error> status() const;

  /// @brief Cancels the Job.
  /// @return Success, or the `Error` explaining why cancellation failed.
  [[nodiscard]] std::expected<void, Error> cancel();

  /// @brief Waits for the Job to reach `Done` or `Canceled`, via QDMI's own
  /// native blocking wait (`QDMI_job_wait`). `timeout` of zero blocks
  /// indefinitely, matching QDMI's own zero-means-infinite convention --
  /// there is no client-side polling here. Because the underlying Driver
  /// session is serialized, a call in flight here can block every other
  /// call on the same Driver (including on a different Job) for up to
  /// `timeout`, or indefinitely if `timeout` is zero; this is a deliberate
  /// v1 tradeoff of isolation for simplicity, not an oversight.
  /// @param timeout The maximum time to wait, or zero to wait indefinitely.
  /// Must not be negative.
  /// @return The Job's final status (`Done` or `Canceled`), or
  /// `ErrorCode::Timeout` if `timeout` was nonzero and elapsed first, or
  /// another `Error` explaining why the wait failed.
  [[nodiscard]] std::expected<JobStatus, Error>
  wait(std::chrono::seconds timeout);

  /// @brief Returns the number of Jobs ahead of this one in its queue
  /// (`QDMI_JOB_PROPERTY_QUEUEPOSITION`). Only present on QDMI
  /// 1.3.3; reports `ErrorCode::NotSupported` on every other Spec Version.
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

  /// @brief Returns the Job's per-Shot measurement records
  /// (`QDMI_JOB_RESULT_SHOTS`) -- the same call shape `counts()` is
  /// derived from, in execution order.
  /// @return One outcome per Shot, or the `Error` explaining why they could
  /// not be read.
  [[nodiscard]] std::expected<std::vector<std::string>, Error> shots() const;

  /// @brief Dense statevector (`QDMI_JOB_RESULT_STATEVECTOR_DENSE`).
  /// Deferred past v1: always fails with `ErrorCode::NotSupported`
  /// without ever calling into QDMI, so this stays true independent of what
  /// any given Device/Driver actually implements. Kept as its own accessor,
  /// the same shape a future v1+ implementation would keep -- only the
  /// return value would then change.
  /// @return Always `ErrorCode::NotSupported` in this build.
  [[nodiscard]] std::expected<std::vector<std::complex<double>>, Error>
  denseStatevector() const;

  /// @brief Dense probabilities (`QDMI_JOB_RESULT_PROBABILITIES_DENSE`).
  /// Deferred past v1, same semantics as `denseStatevector`.
  /// @return Always `ErrorCode::NotSupported` in this build.
  [[nodiscard]] std::expected<std::vector<double>, Error>
  denseProbabilities() const;

  /// @brief Sparse statevector (`QDMI_JOB_RESULT_STATEVECTOR_SPARSE_KEYS`/
  /// `_VALUES`). Deferred past v1 , same semantics as
  /// `denseStatevector`.
  /// @return Always `ErrorCode::NotSupported` in this build.
  [[nodiscard]] std::expected<
      std::unordered_map<std::string, std::complex<double>>, Error>
  sparseStatevector() const;

  /// @brief Sparse probabilities
  /// (`QDMI_JOB_RESULT_PROBABILITIES_SPARSE_KEYS`/`_VALUES`). Deferred past
  /// v1, same semantics as `denseStatevector`.
  /// @return Always `ErrorCode::NotSupported` in this build.
  [[nodiscard]] std::expected<std::unordered_map<std::string, double>, Error>
  sparseProbabilities() const;

private:
  friend class Device;

  /// @brief Constructs a Job handle sharing ownership of its Driver's
  /// control block.
  /// @param rawJob The opaque `QDMI_Job` handle this Job wraps.
  /// @param driver The owning Driver's shared control block.
  /// @param retrieved Whether this handle was obtained via re-attachment
  /// (`Device::retrieveJob`) rather than freshly created --
  /// gates `setPayload`/`setNumShots`/`submit`.
  Job(internal::RawJob *rawJob, std::shared_ptr<internal::DriverImpl> driver,
      bool retrieved = false)
      : rawJob_(rawJob), driver_(std::move(driver)), retrieved_(retrieved) {}

  /// @brief Frees `rawJob_` through the owning Driver, if this handle still
  /// owns one (i.e. has not been moved from).
  void freeRawJob() noexcept;

  internal::RawJob *rawJob_;
  std::shared_ptr<internal::DriverImpl> driver_;
  bool retrieved_;
};

} // namespace mqss::submitter
