/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file QdmiSubmitter.h
/// @brief The sole concrete ISubmitter. It drives a real QDMI device through
///        the version-selected ShimVtable rather than naming a QDMI type
///        directly, so it carries no per-version namespace concerns of its
///        own. Callers go through createSubmitter() in ISubmitter.h.

#pragma once

#include "ShimVtable.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <mqss/submitter/ISubmitter.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace mqss::submitter {

/// @brief Drives one QDMI device behind the QDMI-free ISubmitter interface.
///
/// This class is where the QDMI vocabulary stops: everything it does crosses
/// through a ShimVtable, so nothing above or inside it needs a QDMI header.
class QdmiSubmitter final : public ISubmitter {
public:
  /// @brief Adopt an opened session behind the shim selected for it.
  /// @param vtable The shim compiled for the driver's declared version.
  /// @param session A handle from vtable->openSession(). Owned from here on;
  ///        released via vtable->closeSession() in the destructor.
  /// @param deviceId The identifier to report for the device.
  /// @param clientVersion The QDMI version this build compiled against.
  /// @param driverVersion The QDMI version declared for the driver.
  QdmiSubmitter(const ShimVtable *vtable, ShimHandle session,
                std::string deviceId, AbiVersion clientVersion,
                AbiVersion driverVersion);

  ~QdmiSubmitter() override;

  QdmiSubmitter(const QdmiSubmitter &) = delete;
  QdmiSubmitter &operator=(const QdmiSubmitter &) = delete;
  QdmiSubmitter(QdmiSubmitter &&) = delete;
  QdmiSubmitter &operator=(QdmiSubmitter &&) = delete;

  [[nodiscard]] std::expected<std::uint32_t, Error>
  submitJob(const std::vector<std::string> &programs, std::size_t shots,
            CircuitFormat format) override;

  [[nodiscard]] std::expected<Histogram, Error>
  getJobResultHistogram(std::uint32_t jobId) override;

  [[nodiscard]] std::expected<std::string, Error> getDeviceId() override;
  [[nodiscard]] std::expected<std::size_t, Error> getDeviceNumQubits() override;
  [[nodiscard]] std::expected<DeviceStatus, Error> getDeviceStatus() override;
  [[nodiscard]] std::expected<std::vector<std::string>, Error>
  getDeviceInstructions() override;
  [[nodiscard]] std::expected<std::vector<std::pair<std::size_t, std::size_t>>,
                              Error>
  getDeviceConnectivity() override;
  [[nodiscard]] std::expected<std::vector<CircuitFormat>, Error>
  getDeviceSupportedCircuitFormats() override;

  [[nodiscard]] AbiVersion getClientAbiVersion() const noexcept override {
    return clientVersion;
  }
  [[nodiscard]] AbiVersion getDriverAbiVersion() const noexcept override {
    return driverVersion;
  }

private:
  const ShimVtable *vtable;
  ShimHandle session;
  std::string deviceId;
  AbiVersion clientVersion;
  AbiVersion driverVersion;
  /// @brief Job handles from vtable->submitJob(), keyed by the ID handed back
  ///        to the caller. An entry is released here (vtable->releaseJob())
  ///        only if the submitter is destroyed before it is collected;
  ///        getJobResultHistogram() erases it itself once collectJob()
  ///        actually consumes the handle.
  std::unordered_map<std::uint32_t, ShimHandle> activeJobs;
  std::uint32_t nextJobId{1};
};

} // namespace mqss::submitter
