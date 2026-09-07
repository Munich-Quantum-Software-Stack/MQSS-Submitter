/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file ISubmitter.h
/// @brief The QDMI-free boundary between QRM&CI and a quantum device. Nothing
///        below this header -- no QDMI type, enum, handle or loader detail --
///        is visible to a caller, so QRM&CI's public headers never depend on
///        the QDMI vintage this build happens to speak.

#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mqss::submitter {

/// @brief Whether a device can currently accept work.
enum class DeviceStatus : std::uint8_t {
  Offline,     ///< Not reachable.
  Idle,        ///< Reachable and free.
  Busy,        ///< Reachable and working.
  Error,       ///< Reachable and faulted.
  Maintenance, ///< Deliberately out of service.
  Calibration, ///< Out of service while calibrating.
  Unknown,     ///< The device reported a status this build does not know.
};

/// @brief A circuit payload format a device accepts.
enum class CircuitFormat : std::uint8_t {
  Qasm2,             ///< OpenQASM 2.
  Qasm3,             ///< OpenQASM 3.
  QirBaseString,     ///< QIR base profile, as text.
  QirBaseModule,     ///< QIR base profile, as a bitcode module.
  QirAdaptiveString, ///< QIR adaptive profile, as text.
  QirAdaptiveModule, ///< QIR adaptive profile, as a bitcode module.
  Calibration,       ///< A calibration payload.
  Qpy,               ///< Qiskit QPY.
  IqmJson,           ///< IQM's JSON circuit format.
  BatchJob,          ///< A batch of jobs.
  Unknown,           ///< A format this build does not know.
};

/// @brief A failure reported by the submitter layer.
struct Error {
  /// @brief What kind of failure occurred, for a caller deciding what to do.
  enum class Kind : std::uint8_t {
    DriverNotFound,   ///< The driver library was absent or would not load.
    AbiMismatch,      ///< The declared driver QDMI minor is not this build's.
    DeviceNotFound,   ///< No device matched the configured name.
    SubmissionFailed, ///< The device refused a job.
    DeviceError,      ///< The device faulted while working or reporting.
    InvalidArgument,  ///< A caller-supplied value was malformed.
    Internal,         ///< An invariant of this layer was violated.
  };

  /// @brief The kind of failure.
  Kind kind;
  /// @brief A human-readable description, for logs.
  std::string detail;
};

/// @brief Name an error kind for a log line.
/// @param kind The kind to name.
/// @return The enumerator's own name, e.g. `AbiMismatch`.
[[nodiscard]] std::string_view toString(Error::Kind kind) noexcept;

/// @brief One counts map per circuit in a job, or nullopt for a circuit that
///        produced none.
using Histogram =
    std::vector<std::optional<std::map<std::string, std::size_t>>>;

/// @brief A QDMI version identity: major, minor and patch.
///
/// Identity and compatibility are different questions and have different
/// operators. `operator==` answers "is this the same release?" -- it compares
/// all three fields, because the version registry is keyed per patch release.
/// isCompatibleWith() answers "can these two speak to each other?" and applies
/// QDMI's own rule, which ignores the patch.
struct AbiVersion {
  std::uint32_t major{}; ///< The major version.
  std::uint32_t minor{}; ///< The minor version.
  std::uint32_t patch{}; ///< The patch version.

  friend bool operator==(const AbiVersion &, const AbiVersion &) = default;

  /// @brief Whether a driver at @p other can be driven by a client at this
  ///        version.
  /// @param other The version to compare against.
  /// @return True when major and minor both match. QDMI guarantees
  ///         compatibility across patch releases within one minor and makes no
  ///         promise across minors, so the patch is deliberately ignored.
  [[nodiscard]] constexpr bool
  isCompatibleWith(const AbiVersion &other) const noexcept {
    return major == other.major && minor == other.minor;
  }
};

/// @brief Render a version as `major.minor.patch`.
/// @param version The version to render.
/// @return The dotted form, for log lines and error details.
[[nodiscard]] std::string toString(const AbiVersion &version);

/// @brief The QDMI version this build compiled against.
/// @return The compiled-in major.minor.patch. Cannot be configured at
///         runtime: it is a property of the headers this binary was built
///         with.
[[nodiscard]] AbiVersion clientAbiVersion() noexcept;

/// @brief Parse a QDMI version a deployment declares for its driver.
/// @param text `major.minor` or `major.minor.patch`; the patch is retained,
///        defaulting to 0 when only `major.minor` is given.
/// @return The parsed version, or an InvalidArgument error naming @p text.
[[nodiscard]] std::expected<AbiVersion, Error>
parseAbiVersion(std::string_view text);

/// @brief Submits circuits to one quantum device and reports its capabilities.
///
/// Every operation reports failure through std::expected rather than throwing,
/// so a caller can act on a device problem without unwinding.
///
/// Not thread-safe. An implementation is free to keep mutable per-job state --
/// QdmiSubmitter does -- so one instance must be driven from one thread at a
/// time. Both QRM&CI daemons are single-threaded, so this costs nothing today;
/// a caller that fans submission out across threads needs one submitter per
/// thread or its own serialisation.
class ISubmitter {
public:
  ISubmitter() = default;
  virtual ~ISubmitter() = default;

  ISubmitter(const ISubmitter &) = delete;
  ISubmitter &operator=(const ISubmitter &) = delete;
  ISubmitter(ISubmitter &&) = delete;
  ISubmitter &operator=(ISubmitter &&) = delete;

  /// @brief Submit circuits as one job without waiting for its result.
  /// @param programs The circuit payloads, one per circuit.
  /// @param shots The number of shots to run for each circuit.
  /// @param format The format @p programs are written in.
  /// @return The job's ID, for getJobResultHistogram(), or a SubmissionFailed
  ///         error if the device refused it.
  [[nodiscard]] virtual std::expected<std::uint32_t, Error>
  submitJob(const std::vector<std::string> &programs, std::size_t shots,
            CircuitFormat format) = 0;

  /// @brief Wait for a submitted job and collect its result.
  ///
  /// A job is consumed only when a result is actually taken: a failed
  /// collection leaves it collectable, so a DeviceError -- which the pipeline
  /// classifies as retryable -- can in fact be retried.
  /// @param jobId A job ID from submitJob().
  /// @return One histogram entry per circuit, an Internal error if @p jobId
  ///         was never submitted or has already been collected, or a
  ///         DeviceError if the device faulted.
  [[nodiscard]] virtual std::expected<Histogram, Error>
  getJobResultHistogram(std::uint32_t jobId) = 0;

  /// @brief Get the device's identifier.
  /// @return The device ID, or a DeviceError if it could not be read.
  [[nodiscard]] virtual std::expected<std::string, Error> getDeviceId() = 0;

  /// @brief Get the device's qubit count.
  /// @return The number of qubits, or a DeviceError if it could not be read.
  [[nodiscard]] virtual std::expected<std::size_t, Error>
  getDeviceNumQubits() = 0;

  /// @brief Get the device's current status.
  /// @return The status, or a DeviceError if it could not be read.
  [[nodiscard]] virtual std::expected<DeviceStatus, Error>
  getDeviceStatus() = 0;

  /// @brief Get the instructions the device supports.
  /// @return The instruction names, or a DeviceError if they could not be
  ///         read.
  [[nodiscard]] virtual std::expected<std::vector<std::string>, Error>
  getDeviceInstructions() = 0;

  /// @brief Get the device's qubit connectivity.
  /// @return Connected qubit index pairs, or a DeviceError if they could not
  ///         be read.
  [[nodiscard]] virtual std::expected<
      std::vector<std::pair<std::size_t, std::size_t>>, Error>
  getDeviceConnectivity() = 0;

  /// @brief Get the circuit formats the device accepts.
  /// @return The supported formats, or a DeviceError if they could not be
  ///         read.
  [[nodiscard]] virtual std::expected<std::vector<CircuitFormat>, Error>
  getDeviceSupportedCircuitFormats() = 0;

  /// @brief The QDMI version this build compiled against, for log lines.
  /// @return The client's major.minor.
  [[nodiscard]] virtual AbiVersion getClientAbiVersion() const noexcept = 0;

  /// @brief The QDMI version the deployment declared for this driver.
  /// @return The declared major.minor, as accepted by createSubmitter().
  [[nodiscard]] virtual AbiVersion getDriverAbiVersion() const noexcept = 0;
};

/// @brief Open a device and return the submitter that drives it.
///
/// The deployment declares which QDMI version its driver was built against;
/// that declaration selects one of the seven client shims this build carries.
/// The driver's symbols are then probed and must not contradict it.
///
/// The declaration is authoritative rather than the probe because no probe can
/// recover a patch level from any supported driver, and across 1.2.0-1.3.2 the
/// exported client function set is identical, so not even a minor is
/// recoverable. The probe can only refute a declaration, never confirm one.
///
/// A version outside the supported set is refused rather than approximated: a
/// driver whose ABI this build has not compiled against cannot be driven
/// safely, and two entry points in the supported range already changed
/// signature under an unchanged symbol name.
///
/// @param driverName The QDMI driver library to load.
/// @param deviceName The device to open, or empty for the first available.
/// @param deviceId The identifier to report for the opened device.
/// @param token The client authentication token.
/// @param driverQdmiVersion The QDMI version the driver was built against,
///        `major.minor` or `major.minor.patch`.
/// @return The submitter, or an error: InvalidArgument if
///         @p driverQdmiVersion does not parse, AbiMismatch if it names a
///         version outside the supported set or one the driver's symbols
///         contradict, Internal if the build's shim registry is out of step
///         with itself, DriverNotFound if the library would not load, or
///         DeviceNotFound if @p deviceName matched nothing.
[[nodiscard]] std::expected<std::unique_ptr<ISubmitter>, Error>
createSubmitter(std::string_view driverName, std::string_view deviceName,
                std::string_view deviceId, std::string_view token,
                std::string_view driverQdmiVersion);

} // namespace mqss::submitter
