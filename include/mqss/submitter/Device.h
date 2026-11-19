/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Capability.h>
#include <mqss/submitter/Driver.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <mqss/submitter/Operation.h>
#include <mqss/submitter/Placement.h>
#include <mqss/submitter/ScaledValue.h>
#include <mqss/submitter/Site.h>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mqss::submitter {

class Client;

namespace testing {
struct DeviceAccess;
} // namespace testing

namespace internal {
struct JobPlacement;
} // namespace internal

/// @brief How finely a Device's pulse-level control can be addressed
/// (`QDMI_DEVICE_PROPERTY_PULSESUPPORT`).
enum class PulseSupportLevel {
  /// @brief The Device exposes no pulse-level control.
  None,
  /// @brief Pulses may be addressed per Site.
  Site,
  /// @brief Pulses may be addressed per channel.
  Channel,
  /// @brief Pulses may be addressed per Site and per channel.
  SiteAndChannel,
};

/// @brief A move-only, RAII handle to a Device opened through a Driver.
/// Keeps the owning Driver alive for as long as it exists.
class Device {
public:
  Device(const Device &) = delete;
  Device &operator=(const Device &) = delete;
  Device(Device &&) noexcept = default;
  Device &operator=(Device &&) noexcept = default;
  ~Device() = default;

  /// @brief Returns the Device's name, as reported by the Driver
  /// (`QDMI_DEVICE_PROPERTY_NAME`) — never the caller-supplied Device ID.
  /// @return The Driver-reported Device name.
  [[nodiscard]] std::string_view name() const { return name_; }

  /// @brief Returns the Device ID this Device was opened with:
  /// caller-supplied when given to `Client::openDevice`, defaulting to
  /// `name()` otherwise.
  /// @return The Device ID.
  [[nodiscard]] std::string_view deviceId() const { return deviceId_; }

  /// @brief Returns this Device's Child Devices
  /// (`QDMI_DEVICE_PROPERTY_CHILDDEVICES`, Spec Version 1.3.1+), such as
  /// the cores of a multicore Device, in the Driver's order. Each Child
  /// Device shares this Device's Driver and Spec Version; its Device ID is
  /// its name. A Child Device keeps working after this handle is destroyed.
  ///
  /// The list was read once, when the Driver loaded, so this makes no
  /// Driver call. The library uses a Driver's list only if it follows the
  /// Child Device rule (see `docs/usage.md`): every child is also one of
  /// the Driver's own Devices, the list is well formed, and each child has
  /// one parent and no children of its own.
  /// @return The Child Devices, possibly empty. `ErrorCode::NotSupported`
  /// before Spec Version 1.3.1, or when the Driver's list breaks the Child
  /// Device rule; the Driver's own error when its query failed.
  [[nodiscard]] std::expected<std::vector<Device>, Error> children() const;

  /// @brief Returns the Device's version (`QDMI_DEVICE_PROPERTY_VERSION`).
  /// @return The Device's version, or the `Error` explaining why it could
  /// not be read.
  [[nodiscard]] std::expected<std::string, Error> deviceVersion() const;

  /// @brief Returns the QDMI library version the Driver implements
  /// (`QDMI_DEVICE_PROPERTY_LIBRARYVERSION`).
  /// @return The library version, or the `Error` explaining why it could not
  /// be read.
  [[nodiscard]] std::expected<std::string, Error> libraryVersion() const;

  /// @brief Returns the Device's current status
  /// (`QDMI_DEVICE_PROPERTY_STATUS`), reusing
  /// `mqss::protocol::v1::BackendStatus`.
  /// @return The Device's status, or the `Error` explaining why it could not
  /// be read. `ErrorCode::NotSupported` if the Driver reports a value QDMI
  /// does not define.
  [[nodiscard]] std::expected<mqss::protocol::v1::BackendStatus, Error>
  status() const;

  /// @brief Returns the Device's own count of the qubits it exposes
  /// (`QDMI_DEVICE_PROPERTY_QUBITSNUM`) -- a single number the Driver
  /// reports directly, independent of `sites()`. On a Device where a
  /// qubit is not simply one Site (e.g. one logical qubit realized over
  /// several physical Sites), this is the number a caller comparing
  /// against a circuit's qubit count wants, not `siteCount()`.
  /// @return The qubit count, or the `Error` explaining why it could not be
  /// read.
  [[nodiscard]] std::expected<std::uint64_t, Error> qubitsNum() const;

  /// @brief Returns how many Sites `sites()` reports, without resolving
  /// each one the way `sites()` does (`QDMI_DEVICE_PROPERTY_SITES`, the
  /// same raw handle list `sites()` reads). A Site is one individually
  /// addressable physical location, which on some Devices is a finer unit
  /// than a qubit; use this when sizing or indexing into `sites()`, not as
  /// a qubit count.
  /// @return The Site count, or the `Error` explaining why it could not be
  /// read.
  [[nodiscard]] std::expected<std::uint64_t, Error> siteCount() const;

  /// @brief Returns every Site the Device has
  /// (`QDMI_DEVICE_PROPERTY_SITES`), each with its own, independently
  /// optional metrics.
  /// @return The Device's Sites, or the `Error` explaining why they could
  /// not be read.
  [[nodiscard]] std::expected<std::vector<Site>, Error> sites() const;

  /// @brief Returns every Operation the Device supports
  /// (`QDMI_DEVICE_PROPERTY_OPERATIONS`), each queryable for its own
  /// metrics.
  /// @return The Device's Operations, or the `Error` explaining why they
  /// could not be read.
  [[nodiscard]] std::expected<std::vector<Operation>, Error> operations() const;

  /// @brief Returns the name of every Operation the Device supports
  /// (`QDMI_DEVICE_PROPERTY_OPERATIONS`, `QDMI_OPERATION_PROPERTY_NAME`).
  /// @return The Operation names, or the `Error` explaining why they could
  /// not be read.
  [[nodiscard]] std::expected<std::vector<std::string>, Error>
  operationNames() const;

  /// @brief Returns the Device's coupling map
  /// (`QDMI_DEVICE_PROPERTY_COUPLINGMAP`) as pairs of positions
  /// within the Device's Site list (`QDMI_DEVICE_PROPERTY_SITES`); each pair
  /// is one coupled, ordered (from, to) Site position.
  /// @return The coupling map, or the `Error` explaining why it could not be
  /// read. `ErrorCode::Fatal` if the Driver lists an odd number of Site
  /// handles, which leaves one without a partner, or a Site not in the
  /// Device's Site list.
  [[nodiscard]] std::expected<
      std::vector<std::pair<std::uint64_t, std::uint64_t>>, Error>
  couplingMap() const;

  /// @brief Returns whether the Device currently needs calibration
  /// (`QDMI_DEVICE_PROPERTY_NEEDSCALIBRATION`).
  /// @return Whether calibration is needed, or the `Error` explaining why it
  /// could not be read.
  [[nodiscard]] std::expected<bool, Error> needsCalibration() const;

  /// @brief Returns the Device's pulse-level control granularity
  /// (`QDMI_DEVICE_PROPERTY_PULSESUPPORT`).
  /// @return The pulse support level, or the `Error` explaining why it could
  /// not be read. `ErrorCode::NotSupported` if the Driver reports a value QDMI
  /// does not define.
  [[nodiscard]] std::expected<PulseSupportLevel, Error>
  pulseSupportLevel() const;

  /// @brief Returns the Device's length unit
  /// (`QDMI_DEVICE_PROPERTY_LENGTHUNIT`).
  /// @return The length unit, or the `Error` explaining why it could not be
  /// read.
  [[nodiscard]] std::expected<std::string, Error> lengthUnit() const;

  /// @brief Returns the Device's length scale factor
  /// (`QDMI_DEVICE_PROPERTY_LENGTHSCALEFACTOR`): every raw
  /// length value reported by the Device must be multiplied by this to
  /// obtain a physical length, in `lengthUnit()`. Defaults to `1.0` when the
  /// Device does not report one, per the QDMI Spec's own documented default.
  /// @return The length scale factor, or the `Error` explaining why it could
  /// not be read.
  [[nodiscard]] std::expected<double, Error> lengthScaleFactor() const;

  /// @brief Returns the Device's duration unit
  /// (`QDMI_DEVICE_PROPERTY_DURATIONUNIT`).
  /// @return The duration unit, or the `Error` explaining why it could not
  /// be read.
  [[nodiscard]] std::expected<std::string, Error> durationUnit() const;

  /// @brief Returns the Device's duration scale factor
  /// (`QDMI_DEVICE_PROPERTY_DURATIONSCALEFACTOR`): every raw
  /// duration value reported by the Device must be multiplied by this to
  /// obtain a physical duration, in `durationUnit()`. Defaults to `1.0` when
  /// the Device does not report one, per the QDMI Spec's own documented
  /// default.
  /// @return The duration scale factor, or the `Error` explaining why it
  /// could not be read.
  [[nodiscard]] std::expected<double, Error> durationScaleFactor() const;

  /// @brief Returns the minimum required distance between atoms during
  /// quantum computation (`QDMI_DEVICE_PROPERTY_MINATOMDISTANCE`),
  /// carrying both the raw value and the scaled, `lengthUnit()`-tagged
  /// physical value.
  /// @return The minimum atom distance, or the `Error` explaining why it
  /// could not be read.
  [[nodiscard]] std::expected<ScaledValue<Dimension::Length>, Error>
  minAtomDistance() const;

  /// @brief Returns the Payload formats the Device accepts
  /// (`QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS`), reusing
  /// `mqss::protocol::v1::CircuitFormat`. An entry this build does not
  /// recognize is reported as `CIRCUIT_FORMAT_UNSPECIFIED` rather than
  /// dropped from the list.
  /// @return The supported Payload formats, or the `Error` explaining why
  /// they could not be read.
  [[nodiscard]] std::expected<std::vector<mqss::protocol::v1::CircuitFormat>,
                              Error>
  supportedPayloadFormats() const;

  /// @brief Returns the number of Jobs currently waiting on the Device
  /// (`QDMI_DEVICE_PROPERTY_QUEUELENGTH`). Only present on QDMI 1.3.3;
  /// reports `ErrorCode::NotSupported` on every other Spec Version.
  /// @return The queue length, or the `Error` explaining why it could not be
  /// read.
  [[nodiscard]] std::expected<std::uint64_t, Error> queueLength() const;

  /// @brief Reads one of the Device's vendor custom properties
  /// (`QDMI_DEVICE_PROPERTY_CUSTOM1`–`CUSTOM5`), which have no named
  /// accessor because their meaning is vendor-defined. Supported for `T` in
  /// `std::string`, `double`, `std::uint64_t`, `std::int64_t`.
  /// @param customPropertyIndex Which custom property to read: `1` through
  /// `5`, corresponding to `CUSTOM1`–`CUSTOM5`.
  /// @return The custom property's value, or the `Error` explaining why it
  /// could not be read.
  template <typename T>
  [[nodiscard]] std::expected<T, Error>
  customProperty(int customPropertyIndex) const;

  /// @brief Probes whether a Capability is available on this Device. Never
  /// submits; `Capability::BatchJobs` may create and free one unsubmitted Job.
  /// @param capability The Capability being probed.
  /// @return True if the Capability is available.
  [[nodiscard]] bool supports(Capability capability) const;

  /// @brief Creates a new Job on this Device (`QDMI_device_create_job`).
  /// @return The created Job, or the `Error` explaining why it could not be
  /// created.
  [[nodiscard]] std::expected<Job, Error> createJob() const;

  /// @brief Creates a new Job on this Device and sets its Payload and shot
  /// count from `request`, in one call. Does **not** submit -- the returned
  /// Job is an ordinary unsubmitted Job, indistinguishable from one built
  /// through the staged `createJob()` -> `setPayload()` -> `setNumShots()`
  /// flow, so it feeds `createBatchJob` directly.
  /// @param request The Payload, format and shot count to create the Job
  /// with.
  /// @return The created Job, or the `Error` explaining why it could not be
  /// created or configured.
  [[nodiscard]] std::expected<Job, Error>
  createJob(const JobRequest &request) const;

  /// @brief Creates, configures and submits a Job on this Device or a Child
  /// Device. Auto tries ChildBatch, ChildStandalone, then Standalone; Self
  /// uses only Standalone; On(child) tries the two child workflows.
  /// @param request The Payload, format and shot count.
  /// @param placement Where the Job may run.
  /// @return The submitted Job, or the Error naming failed attempts.
  [[nodiscard]] std::expected<Job, Error>
  submitJob(const JobRequest &request,
            Placement placement = Placement::Auto()) const;

  /// @brief Re-attaches to an existing, previously submitted Job by its
  /// persistent ID (`QDMI_session_retrieve_job_by_id`). Available on QDMI
  /// 1.3.3 only; reports `ErrorCode::NotSupported` on every other Spec
  /// Version, which has no entry point for it. This library never emulates
  /// re-attachment by persisting Job state of its own, since that state could
  /// drift from what the Driver actually did with the Job.
  /// The returned handle rejects `setPayload`/`setNumShots`/`submit` with
  /// `ErrorCode::BadState`.
  /// @param jobId The persistent ID returned by the original Job's `id()`.
  /// @return The re-attached Job, or the `Error` explaining why it could
  /// not be retrieved.
  [[nodiscard]] std::expected<Job, Error>
  retrieveJob(std::string_view jobId) const;

  /// @brief Assembles a batch Job from already-configured, unsubmitted
  /// Jobs (`QDMI_PROGRAM_FORMAT_BATCHJOB`, 1.3.1+). Unlike an ordinary
  /// Payload, a batch Job's Payload is a list of Job handles; this library
  /// builds that list without interpreting what is inside each constituent
  /// Job.
  /// The Jobs may belong to this Device or to its Child Devices; the Driver
  /// or Device decides which it accepts. `jobs` are not consumed: they
  /// remain independently owned by the caller.
  /// Members' Payloads are not checked; they reach the Driver as supplied.
  ///
  /// QDMI's rules for a batch Job: results are read from the constituent
  /// Jobs, and the batch Job's own results are `ErrorCode::NotSupported`;
  /// constituent Jobs can be checked or waited on if the Device supports
  /// it; cancelling a constituent Job is `ErrorCode::NotSupported`; and
  /// submitting a batch that holds an already-submitted Job is
  /// `ErrorCode::BadState`. Keep the constituent Jobs alive until the batch
  /// Job has finished: their results are read from them, and a Driver other
  /// than `mqss-qdmi-driver` may not handle them being freed earlier.
  ///
  /// An empty `jobs` is passed on as an empty batch for the Driver or
  /// Device to accept or reject.
  /// @param jobs The already-configured, unsubmitted constituent Jobs.
  /// @return The assembled batch Job, or the `Error` explaining why it
  /// could not be assembled. `ErrorCode::InvalidArgument`, without any
  /// Driver call, if the Spec Version is older than 1.3.1, or if a Job has
  /// been moved from, is a ChildBatch Job, or belongs to a different Driver;
  /// the Spec Version is
  /// checked first. Before 1.3.1 QDMI has no batch format, so the request
  /// itself is invalid -- unlike `queueLength()` or `retrieveJob()`, which
  /// report a feature their Spec Version lacks as `ErrorCode::NotSupported`.
  /// From 1.3.1, a Driver or Device that does not accept the batch reports
  /// its own error, such as `ErrorCode::NotSupported`.
  [[nodiscard]] std::expected<Job, Error>
  createBatchJob(std::span<const Job> jobs) const;

private:
  friend class Client;
  friend class Driver;
  friend struct testing::DeviceAccess;
  friend struct internal::JobPlacement;
  friend class Placement;

  /// @brief Constructs a Device handle sharing ownership of its Driver's
  /// control block.
  /// @param name The Driver-reported Device name.
  /// @param deviceId The Device ID this Device was opened with.
  /// @param rawDevice The opaque `QDMI_Device` handle this Device wraps.
  /// @param driver The owning Driver's shared control block.
  Device(std::string name, std::string deviceId, internal::RawDevice *rawDevice,
         std::shared_ptr<internal::DriverImpl> driver)
      : name_(std::move(name)), deviceId_(std::move(deviceId)),
        rawDevice_(rawDevice), driver_(std::move(driver)) {}

  std::string name_;
  std::string deviceId_;
  internal::RawDevice *rawDevice_;
  std::shared_ptr<internal::DriverImpl> driver_;
};

} // namespace mqss::submitter
