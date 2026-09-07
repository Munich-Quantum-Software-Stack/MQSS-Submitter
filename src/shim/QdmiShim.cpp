/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file QdmiShim.cpp
/// @brief One QDMI client generation's implementation of ShimVtable.
///
/// COMPILED ONCE PER SUPPORTED QDMI VERSION. Every instantiation sees exactly
/// one QDMI header set and lives in the namespace MQSS_QDMI_NS names, so seven
/// copies of same-named QDMI enum types never meet.
///
/// Traits from ShimTraits.h are named UNQUALIFIED here -- this code is already
/// inside mqss::submitter::shim::MQSS_QDMI_NS. Writing shim::kHasBatchJobFormat
/// would name the parent namespace and fail to compile.
///
/// There is no #if anywhere below. Identifier existence is resolved by
/// ShimAbi.h; behaviour is selected by `if constexpr` over ShimTraits.h.

#include "ShimVtable.h"
#include "qdmi.hpp"
#include "qdmi_lib.hpp"
#include "shim/ShimAbi.h"
#include "shim/ShimEnumMapping.h"
#include "shim/ShimNamespace.h"
#include "shim/ShimTraits.h"

#include <cstddef>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

MQSS_SHIM_NS_BEGIN

namespace {

/// @brief Translate a wrapper error into a submitter error of a given kind.
/// @param error The wrapper error to translate.
/// @param kind The kind this call site's failures belong to.
/// @return The submitter error, carrying the wrapper's detail verbatim.
::mqss::submitter::Error mapQdmiError(const qdmi::Error &error,
                                      ::mqss::submitter::Error::Kind kind) {
  return ::mqss::submitter::Error{kind, error.detail};
}

/// @brief Translate a wrapper error into a DeviceError.
///
/// A named helper rather than a lambda repeated at each device-property call
/// site: `mapQdmiError(error, ::mqss::submitter::Error::Kind::DeviceError)`
/// used to appear as an identical closure in deviceId(), deviceNumQubits()
/// and deviceStatus(), one copy per std::expected::transform_error() call.
/// @param error The wrapper error to translate.
/// @return The submitter error, carrying the wrapper's detail verbatim.
::mqss::submitter::Error toDeviceError(const qdmi::Error &error) {
  return mapQdmiError(error, ::mqss::submitter::Error::Kind::DeviceError);
}

/// @brief What a ShimHandle from openSession() points at. Owned by this shim
///        and opaque to every caller, because it holds QDMI-typed members that
///        must not cross the vtable.
struct Session {
  qdmi::Session session;
  qdmi::Device device;
};

/// @brief A submitted job. Every supported version's QDMI job carries exactly
///        one circuit, so a logical job of N circuits is N of them, submitted
///        together so the device can overlap them.
struct Job {
  std::vector<qdmi::Job> jobs;
};

/// @brief Open a driver library and select a device on it.
/// @param driverName The driver library to load.
/// @param deviceName The device to open, or empty for the first available.
/// @param token The client authentication token.
/// @return A session handle owning the driver and device, or an error.
std::expected<::mqss::submitter::ShimHandle, ::mqss::submitter::Error>
openSession(std::string_view driverName, std::string_view deviceName,
            std::string_view token) {
  auto session =
      qdmi::Session::create(std::string(driverName), std::string(token));
  if (!session) {
    return std::unexpected(mapQdmiError(
        session.error(), ::mqss::submitter::Error::Kind::DriverNotFound));
  }

  auto devices = session->get_devices();
  if (!devices) {
    return std::unexpected(mapQdmiError(
        devices.error(), ::mqss::submitter::Error::Kind::DeviceNotFound));
  }

  // An empty name means "the first available device".
  if (deviceName.empty()) {
    if (devices->empty()) {
      return std::unexpected(::mqss::submitter::Error{
          ::mqss::submitter::Error::Kind::DeviceNotFound,
          "The driver reported no devices."});
    }
    return static_cast<::mqss::submitter::ShimHandle>(
        new Session{std::move(*session), std::move((*devices)[0])});
  }

  for (auto &candidate : *devices) {
    auto name = candidate.get_name();
    if (!name) {
      return std::unexpected(mapQdmiError(
          name.error(), ::mqss::submitter::Error::Kind::DeviceError));
    }
    if (*name == deviceName) {
      return static_cast<::mqss::submitter::ShimHandle>(
          new Session{std::move(*session), std::move(candidate)});
    }
  }

  return std::unexpected(
      ::mqss::submitter::Error{::mqss::submitter::Error::Kind::DeviceNotFound,
                               "Device not found: " + std::string(deviceName)});
}

/// @brief Close a session and release its driver library.
/// @param session A handle from openSession(). Ignored when null.
void closeSession(::mqss::submitter::ShimHandle session) {
  delete static_cast<Session *>(session);
}

/// @brief Submit circuits as one logical job.
/// @param session A handle from openSession().
/// @param programs The circuit payloads, one per circuit.
/// @param shots Shots to run for each circuit.
/// @param format The already-validated format to submit in.
/// @return A job handle, or an error.
std::expected<::mqss::submitter::ShimHandle, ::mqss::submitter::Error>
submitJob(::mqss::submitter::ShimHandle session,
          const std::vector<std::string> &programs, std::size_t shots,
          CircuitFormat format) {
  if (programs.empty()) {
    return std::unexpected(::mqss::submitter::Error{
        ::mqss::submitter::Error::Kind::SubmissionFailed,
        "No programs provided for submission."});
  }

  const auto qdmiFormat = toQdmiFormat(format);
  if (!qdmiFormat) {
    return std::unexpected(::mqss::submitter::Error{
        ::mqss::submitter::Error::Kind::SubmissionFailed,
        "Circuit format is not one QDMI can express."});
  }

  auto *sessionState = static_cast<Session *>(session);

  std::vector<qdmi::Job> jobs;
  jobs.reserve(programs.size());
  for (const auto &program : programs) {
    auto job = sessionState->device.create_job(
        static_cast<QDMI_Program_Format>(*qdmiFormat), program, shots);
    if (!job) {
      return std::unexpected(mapQdmiError(
          job.error(), ::mqss::submitter::Error::Kind::SubmissionFailed));
    }
    if (auto submitted = job->submit(); !submitted) {
      return std::unexpected(mapQdmiError(
          submitted.error(), ::mqss::submitter::Error::Kind::SubmissionFailed));
    }
    jobs.push_back(std::move(*job));
  }

  return static_cast<::mqss::submitter::ShimHandle>(new Job{std::move(jobs)});
}

/// @brief Wait for a job and collect one histogram entry per circuit.
/// @param job A handle from submitJob(). Released on success.
/// @return The per-circuit histograms, or an error.
std::expected<::mqss::submitter::Histogram, ::mqss::submitter::Error>
collectJob(::mqss::submitter::ShimHandle /*session*/,
           ::mqss::submitter::ShimHandle job) {
  auto *jobState = static_cast<Job *>(job);

  ::mqss::submitter::Histogram histogram;
  histogram.reserve(jobState->jobs.size());

  for (auto &qdmiJob : jobState->jobs) {
    if (auto waited = qdmiJob.wait(); !waited) {
      return std::unexpected(mapQdmiError(
          waited.error(), ::mqss::submitter::Error::Kind::DeviceError));
    }

    auto status = qdmiJob.status();
    if (!status) {
      return std::unexpected(mapQdmiError(
          status.error(), ::mqss::submitter::Error::Kind::DeviceError));
    }

    if (*status != QDMI_JOB_STATUS_DONE && *status != QDMI_JOB_STATUS_FAILED &&
        *status != QDMI_JOB_STATUS_CANCELED) {
      // Still running after a wait() that reported success: no counts to
      // take.
      histogram.emplace_back(std::nullopt);
      continue;
    }

    auto results = qdmiJob.results(QDMI_JOB_RESULT_HIST_KEYS);
    if (!results) {
      return std::unexpected(mapQdmiError(
          results.error(), ::mqss::submitter::Error::Kind::DeviceError));
    }
    if (results->has_value()) {
      histogram.emplace_back(
          std::get<std::map<std::string, std::size_t>>(**results));
    } else {
      histogram.emplace_back(std::nullopt);
    }
  }

  // Only reached on success: a DeviceError above leaves the job alive so a
  // caller that classifies it as retryable has something left to collect.
  delete jobState;
  return histogram;
}

/// @brief Release a job without collecting it.
/// @param job A handle from submitJob(). Ignored when null.
void releaseJob(::mqss::submitter::ShimHandle job) {
  delete static_cast<Job *>(job);
}

/// @brief Read the device's identifier.
///
/// This is the QDMI device's own reported name (device.get_name()), not a
/// caller-supplied identifier: openSession() takes no deviceId parameter for
/// this shim to echo back, unlike the old QdmiSubmitter constructor. Task 10,
/// which owns createSubmitter() and decides what ISubmitter::getDeviceId()
/// reports, must choose deliberately whether that stays this value or layers
/// a caller-supplied override on top.
std::expected<std::string, ::mqss::submitter::Error>
deviceId(::mqss::submitter::ShimHandle session) {
  auto *sessionState = static_cast<Session *>(session);
  return sessionState->device.get_name().transform_error(toDeviceError);
}

/// @brief Read the device's qubit count.
std::expected<std::size_t, ::mqss::submitter::Error>
deviceNumQubits(::mqss::submitter::ShimHandle session) {
  auto *sessionState = static_cast<Session *>(session);
  return sessionState->device.get_num_qubits().transform_error(toDeviceError);
}

/// @brief Read the device's status, already normalised.
std::expected<DeviceStatus, ::mqss::submitter::Error>
deviceStatus(::mqss::submitter::ShimHandle session) {
  auto *sessionState = static_cast<Session *>(session);
  return sessionState->device.get_status()
      .transform([](std::size_t status) {
        return mapDeviceStatus(static_cast<QDMI_Device_Status>(status));
      })
      .transform_error(toDeviceError);
}

/// @brief Read the device's supported instruction names.
std::expected<std::vector<std::string>, ::mqss::submitter::Error>
deviceInstructions(::mqss::submitter::ShimHandle session) {
  auto *sessionState = static_cast<Session *>(session);
  auto operations = sessionState->device.get_operations();
  if (!operations) {
    return std::unexpected(mapQdmiError(
        operations.error(), ::mqss::submitter::Error::Kind::DeviceError));
  }

  std::vector<std::string> instructions;
  instructions.reserve(operations->size());
  for (const auto &operation : *operations) {
    auto name = operation.get_name();
    if (!name) {
      return std::unexpected(mapQdmiError(
          name.error(), ::mqss::submitter::Error::Kind::DeviceError));
    }
    instructions.push_back(std::move(*name));
  }
  return instructions;
}

/// @brief Read the device's coupling map as qubit index pairs.
std::expected<std::vector<std::pair<std::size_t, std::size_t>>,
              ::mqss::submitter::Error>
deviceConnectivity(::mqss::submitter::ShimHandle session) {
  auto *sessionState = static_cast<Session *>(session);
  auto couplingMap = sessionState->device.get_coupling_map();
  if (!couplingMap) {
    return std::unexpected(mapQdmiError(
        couplingMap.error(), ::mqss::submitter::Error::Kind::DeviceError));
  }

  std::vector<std::pair<std::size_t, std::size_t>> connectivity;
  connectivity.reserve(couplingMap->size());
  for (const auto &pair : *couplingMap) {
    auto first = pair.first.get_id();
    if (!first) {
      return std::unexpected(mapQdmiError(
          first.error(), ::mqss::submitter::Error::Kind::DeviceError));
    }
    auto second = pair.second.get_id();
    if (!second) {
      return std::unexpected(mapQdmiError(
          second.error(), ::mqss::submitter::Error::Kind::DeviceError));
    }
    connectivity.emplace_back(*first, *second);
  }
  return connectivity;
}

/// @brief Read the formats the device accepts, already normalised.
std::expected<std::vector<CircuitFormat>, ::mqss::submitter::Error>
deviceSupportedFormats(::mqss::submitter::ShimHandle session) {
  auto *sessionState = static_cast<Session *>(session);
  auto formats = sessionState->device.get_supported_program_formats();
  if (!formats) {
    return std::unexpected(mapQdmiError(
        formats.error(), ::mqss::submitter::Error::Kind::DeviceError));
  }

  std::vector<CircuitFormat> supported;
  supported.reserve(formats->size());
  for (const auto format : *formats) {
    supported.push_back(mapCircuitFormat(static_cast<int>(format)));
  }
  return supported;
}

/// @brief Whether this generation can represent @p format.
/// @param format The seam's format enum.
/// @return False for a format this QDMI version does not define, so the
///         caller refuses it at the seam rather than emitting a constant the
///         driver has never heard of.
///
/// An exhaustive switch with no default label, not an if-chain: every
/// enumerator except BatchJob arrived in 1.2.0, the floor, and is therefore
/// always representable, but that must stay a decision this function states
/// for each one, not a catch-all `return true` that would silently mark a
/// future CircuitFormat enumerator supported. mapCircuitFormat() and
/// toQdmiFormat() in this same file already switch exhaustively; -Wswitch
/// (part of qrmci_enable_warnings) is what turns a missing case here into a
/// build failure instead of a silent gap.
bool supportsFormat(CircuitFormat format) {
  switch (format) {
  case CircuitFormat::Qasm2:
  case CircuitFormat::Qasm3:
  case CircuitFormat::QirBaseString:
  case CircuitFormat::QirBaseModule:
  case CircuitFormat::QirAdaptiveString:
  case CircuitFormat::QirAdaptiveModule:
  case CircuitFormat::Calibration:
  case CircuitFormat::Qpy:
  case CircuitFormat::IqmJson:
    return true;
  case CircuitFormat::BatchJob:
    return kHasBatchJobFormat;
  case CircuitFormat::Unknown:
    return false;
  }
  return false;
}

/// @brief This instantiation's table.
const ::mqss::submitter::ShimVtable kVtable{
    .version = {kVersionMajor, kVersionMinor, kVersionPatch},
    .openSession = openSession,
    .closeSession = closeSession,
    .submitJob = submitJob,
    .collectJob = collectJob,
    .releaseJob = releaseJob,
    .deviceId = deviceId,
    .deviceNumQubits = deviceNumQubits,
    .deviceStatus = deviceStatus,
    .deviceInstructions = deviceInstructions,
    .deviceConnectivity = deviceConnectivity,
    .deviceSupportedFormats = deviceSupportedFormats,
    .supportsFormat = supportsFormat,
};

} // namespace

/// @brief This instantiation's vtable.
/// @return A pointer with static storage duration; never null.
const ::mqss::submitter::ShimVtable *vtable() { return &kVtable; }

MQSS_SHIM_NS_END
