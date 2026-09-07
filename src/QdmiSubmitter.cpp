/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "QdmiSubmitter.h"

#include "DriverProbe.h"
#include "ShimVtable.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mqss/submitter/ISubmitter.h>
#include <mqss/submitter/VersionRegistry.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

mqss::submitter::QdmiSubmitter::QdmiSubmitter(const ShimVtable *vtable,
                                              ShimHandle session,
                                              std::string deviceId,
                                              AbiVersion clientVersion,
                                              AbiVersion driverVersion)
    : vtable(vtable), session(session), deviceId(std::move(deviceId)),
      clientVersion(clientVersion), driverVersion(driverVersion) {}

mqss::submitter::QdmiSubmitter::~QdmiSubmitter() {
  for (const auto &[jobId, job] : activeJobs) {
    vtable->releaseJob(job);
  }
  vtable->closeSession(session);
}

std::expected<std::uint32_t, mqss::submitter::Error>
mqss::submitter::QdmiSubmitter::submitJob(
    const std::vector<std::string> &programs, std::size_t shots,
    CircuitFormat format) {
  if (!vtable->supportsFormat(format)) {
    return std::unexpected(Error{
        Error::Kind::InvalidArgument,
        "QDMI " + toString(driverVersion) + " cannot express circuit format " +
            std::to_string(static_cast<int>(format)) + "."});
  }

  auto job = vtable->submitJob(session, programs, shots, format);
  if (!job) {
    return std::unexpected(job.error());
  }

  const std::uint32_t jobId = nextJobId++;
  activeJobs.emplace(jobId, *job);
  return jobId;
}

std::expected<mqss::submitter::Histogram, mqss::submitter::Error>
mqss::submitter::QdmiSubmitter::getJobResultHistogram(std::uint32_t jobId) {
  const auto it = activeJobs.find(jobId);
  if (it == activeJobs.end()) {
    // A job is consumed once collected, so an unknown or already-collected ID
    // is a caller-sequencing bug rather than a device failure.
    return std::unexpected(
        Error{Error::Kind::Internal,
              "no result found for job " + std::to_string(jobId) +
                  " (it may already have been retrieved or was never "
                  "submitted)."});
  }

  auto histogram = vtable->collectJob(session, it->second);
  if (!histogram) {
    // The job is deliberately kept: a DeviceError here is reported as
    // retryable, and collectJob() leaves the handle alive on failure, so the
    // retry has something left to collect.
    return std::unexpected(histogram.error());
  }

  // Consumed only once a result was actually taken.
  activeJobs.erase(it);
  return std::move(*histogram);
}

std::expected<std::string, mqss::submitter::Error>
mqss::submitter::QdmiSubmitter::getDeviceId() {
  return deviceId;
}

std::expected<std::size_t, mqss::submitter::Error>
mqss::submitter::QdmiSubmitter::getDeviceNumQubits() {
  return vtable->deviceNumQubits(session);
}

std::expected<mqss::submitter::DeviceStatus, mqss::submitter::Error>
mqss::submitter::QdmiSubmitter::getDeviceStatus() {
  return vtable->deviceStatus(session);
}

std::expected<std::vector<std::string>, mqss::submitter::Error>
mqss::submitter::QdmiSubmitter::getDeviceInstructions() {
  return vtable->deviceInstructions(session);
}

std::expected<std::vector<std::pair<std::size_t, std::size_t>>,
              mqss::submitter::Error>
mqss::submitter::QdmiSubmitter::getDeviceConnectivity() {
  return vtable->deviceConnectivity(session);
}

std::expected<std::vector<mqss::submitter::CircuitFormat>,
              mqss::submitter::Error>
mqss::submitter::QdmiSubmitter::getDeviceSupportedCircuitFormats() {
  return vtable->deviceSupportedFormats(session);
}

std::expected<std::unique_ptr<mqss::submitter::ISubmitter>,
              mqss::submitter::Error>
mqss::submitter::createSubmitter(std::string_view driverName,
                                 std::string_view deviceName,
                                 std::string_view deviceId,
                                 std::string_view token,
                                 std::string_view driverQdmiVersion) {
  // The version is resolved before the driver is touched: an unsupported
  // declaration or a build/registry mismatch is a startup failure that must
  // not depend on whether the driver happens to be reachable.
  const auto declared = parseAbiVersion(driverQdmiVersion);
  if (!declared) {
    return std::unexpected(declared.error());
  }

  const VersionTraits *const traits = findVersion(*declared);
  if (traits == nullptr) {
    std::string supported;
    for (const auto &row : kSupportedVersions) {
      supported += (supported.empty() ? "" : ", ") + toString(row.version);
    }
    return std::unexpected(
        Error{Error::Kind::AbiMismatch,
              "QDMI version " + toString(*declared) +
                  " is not supported by this build. Supported versions: " +
                  supported + "."});
  }

  const ShimVtable *const shim = shimForVersion(*declared);
  if (shim == nullptr) {
    // The registry lists a version the build compiled no shim for: the two
    // are out of step, which is a build bug and not an operator error.
    return std::unexpected(Error{
        Error::Kind::Internal,
        "No shim compiled for supported QDMI version " + toString(*declared)});
  }

  const auto probe = probeDriver(driverName);
  if (!probe) {
    return std::unexpected(probe.error());
  }
  if (!probe->admits(*declared)) {
    return std::unexpected(Error{
        Error::Kind::AbiMismatch,
        "The deployment declares QDMI " + toString(*declared) +
            " for driver '" + std::string(driverName) +
            "', but the driver's symbols indicate " + toString(probe->lowest) +
            (probe->lowest == probe->highest
                 ? ""
                 : " to " + toString(probe->highest)) +
            ". Correct the declared version or the driver."});
  }

  auto session = shim->openSession(driverName, deviceName, token);
  if (!session) {
    return std::unexpected(session.error());
  }

  return std::make_unique<QdmiSubmitter>(shim, *session, std::string(deviceId),
                                         clientAbiVersion(), *declared);
}
