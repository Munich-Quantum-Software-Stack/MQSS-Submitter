/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <format>
#include <internal/DeviceProperties.h>
#include <internal/DriverImpl.h>
#include <internal/PayloadFormat.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace mqss::submitter {

namespace {

// QDMI_JOB_PARAMETER_T's enumerators, stable across every supported Spec
// Version -- mirrored here, not included from any vendored QDMI header.
// Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int JobParameterProgramFormat = 0;
constexpr int JobParameterProgram = 1;
constexpr int JobParameterShotsNum = 2;

// QDMI_JOB_PROPERTY_T's enumerators. QUEUEPOSITION is 1.3.3-only; on every
// other Spec Version this build never sends it (queuePosition() refuses
// before making the call). Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int JobPropertyId = 0;
constexpr int JobPropertyProgramFormat = 1;
constexpr int JobPropertyProgram = 2;
constexpr int JobPropertyShotsNum = 3;

// QDMI_JOB_STATUS_T's enumerators, declared in exactly the same order as
// `JobStatus` (Created=0 .. Canceled=5) -- QDMI additionally has FAILED=6,
// which never surfaces as a `JobStatus`. Verified against every vendored
// header in tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int QdmiJobStatusCreated = 0;

// QDMI_JOB_RESULT_T's enumerators this build implements, stable across every
// supported Spec Version -- mirrored here, not included from any vendored
// QDMI header. The remaining six enumerators are deliberately never sent
// (accessors never call into QDMI at all). Verified against every vendored
// header in tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int JobResultShots = 0;
constexpr int JobResultHistKeys = 1;
constexpr int JobResultHistValues = 2;

using internal::PropertyInvoke;
using internal::queryListProperty;
using internal::queryStringProperty;
using internal::queryTrivialProperty;

// Splits a comma-separated bitstring list (QDMI_JOB_RESULT_SHOTS/HIST_KEYS'
// wire shape) into its individual entries. An empty string yields an empty
// list, not a single empty entry.
std::vector<std::string> splitCommaSeparated(const std::string &joined) {
  std::vector<std::string> parts;
  if (joined.empty()) {
    return parts;
  }
  std::size_t start = 0;
  while (true) {
    const std::size_t comma = joined.find(',', start);
    if (comma == std::string::npos) {
      parts.push_back(joined.substr(start));
      break;
    }
    parts.push_back(joined.substr(start, comma - start));
    start = comma + 1;
  }
  return parts;
}

} // namespace

void Job::freeRawJob() noexcept {
  if (rawJob_ != nullptr && driver_ != nullptr) {
    driver_->jobFree()(rawJob_);
  }
}

Job::Job(Job &&other) noexcept
    : rawJob_(other.rawJob_), driver_(std::move(other.driver_)),
      retrieved_(other.retrieved_) {
  other.rawJob_ = nullptr;
}

Job &Job::operator=(Job &&other) noexcept {
  if (this != &other) {
    freeRawJob();
    rawJob_ = other.rawJob_;
    driver_ = std::move(other.driver_);
    retrieved_ = other.retrieved_;
    other.rawJob_ = nullptr;
  }
  return *this;
}

Job::~Job() { freeRawJob(); }

std::expected<std::string, Error> Job::id() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->jobQueryProperty()(rawJob_, JobPropertyId, size, value,
                                       sizeRet);
  };
  return queryStringProperty(invoke, "job id");
}

std::expected<void, Error>
Job::setPayload(mqss::protocol::v1::CircuitFormat format,
                const std::vector<std::byte> &payload) {
  if (retrieved_) {
    return std::unexpected(
        Error{ErrorCode::BadState,
              "cannot set payload on a re-attached job: QDMI forbids "
              "setting parameters on a retrieved job"});
  }
  const auto rawFormat = internal::rawPayloadFormatForCircuitFormat(format);
  if (!rawFormat) {
    return std::unexpected(
        Error{ErrorCode::InvalidArgument,
              "payload format has no QDMI counterpart to set"});
  }
  const int rawFormatValue = *rawFormat;
  const int status =
      driver_->jobSetParameter()(rawJob_, JobParameterProgramFormat,
                                 sizeof(rawFormatValue), &rawFormatValue);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "payload format"});
  }
  const int programStatus = driver_->jobSetParameter()(
      rawJob_, JobParameterProgram, payload.size(), payload.data());
  if (programStatus < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(programStatus), "payload"});
  }
  return {};
}

std::expected<void, Error> Job::setNumShots(std::uint64_t numShots) {
  if (retrieved_) {
    return std::unexpected(
        Error{ErrorCode::BadState,
              "cannot set shot count on a re-attached job: QDMI forbids "
              "setting parameters on a retrieved job"});
  }
  const int status = driver_->jobSetParameter()(rawJob_, JobParameterShotsNum,
                                                sizeof(numShots), &numShots);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "shot count"});
  }
  return {};
}

std::expected<void, Error> Job::submit() {
  if (retrieved_) {
    return std::unexpected(
        Error{ErrorCode::BadState,
              "cannot submit a re-attached job: QDMI forbids submitting a "
              "retrieved job again"});
  }
  const int status = driver_->jobSubmit()(rawJob_);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "job submit"});
  }
  return {};
}

std::expected<JobStatus, Error> Job::status() const {
  int rawStatus = QdmiJobStatusCreated;
  const int status = driver_->jobCheck()(rawJob_, &rawStatus);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "job status"});
  }
  // QDMI_JOB_STATUS_T's enumerators (CREATED=0 .. CANCELED=5) are declared
  // in exactly the same order as `JobStatus`; QDMI's further FAILED=6 never
  // reaches here (a failed Job surfaces as an error on
  // get_results, not as a status QDMI_job_check itself ever reports for a
  // still-running Job).
  return static_cast<JobStatus>(rawStatus);
}

std::expected<void, Error> Job::cancel() {
  const int status = driver_->jobCancel()(rawJob_);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "job cancel"});
  }
  return {};
}

std::expected<JobStatus, Error> Job::wait(std::chrono::seconds timeout) {
  if (timeout.count() < 0) {
    return std::unexpected(Error{ErrorCode::InvalidArgument,
                                 "job wait timeout must not be negative"});
  }
  const int waitStatus =
      driver_->jobWait()(rawJob_, static_cast<std::size_t>(timeout.count()));
  if (waitStatus < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(waitStatus), "job wait"});
  }
  return status();
}

std::expected<std::uint64_t, Error> Job::queuePosition() const {
  if (!driver_->descriptor().hasQueuePosition) {
    return std::unexpected(
        Error{ErrorCode::NotSupported,
              "queue position is not available on this Spec Version"});
  }
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->jobQueryProperty()(
        rawJob_, driver_->descriptor().jobPropertyQueuePosition, size, value,
        sizeRet);
  };
  return queryTrivialProperty<std::uint64_t>(invoke, "queue position");
}

std::expected<mqss::protocol::v1::CircuitFormat, Error>
Job::payloadFormat() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->jobQueryProperty()(rawJob_, JobPropertyProgramFormat, size,
                                       value, sizeRet);
  };
  const auto raw = queryTrivialProperty<int>(invoke, "payload format");
  if (!raw) {
    return std::unexpected(raw.error());
  }
  return internal::circuitFormatForRawPayloadFormat(*raw);
}

std::expected<std::vector<std::byte>, Error> Job::payload() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->jobQueryProperty()(rawJob_, JobPropertyProgram, size, value,
                                       sizeRet);
  };
  return queryListProperty<std::byte>(invoke, "payload");
}

std::expected<std::uint64_t, Error> Job::numShots() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->jobQueryProperty()(rawJob_, JobPropertyShotsNum, size,
                                       value, sizeRet);
  };
  return queryTrivialProperty<std::uint64_t>(invoke, "shot count");
}

std::expected<Counts, Error> Job::counts() const {
  const PropertyInvoke keysInvoke = [this](std::size_t size, void *value,
                                           std::size_t *sizeRet) {
    return driver_->jobGetResults()(rawJob_, JobResultHistKeys, size, value,
                                    sizeRet);
  };
  const auto joinedKeys = queryStringProperty(keysInvoke, "result counts");
  if (!joinedKeys) {
    return std::unexpected(joinedKeys.error());
  }
  const PropertyInvoke valuesInvoke = [this](std::size_t size, void *value,
                                             std::size_t *sizeRet) {
    return driver_->jobGetResults()(rawJob_, JobResultHistValues, size, value,
                                    sizeRet);
  };
  const auto values =
      queryListProperty<std::size_t>(valuesInvoke, "result counts");
  if (!values) {
    return std::unexpected(values.error());
  }
  const auto keys = splitCommaSeparated(*joinedKeys);
  if (keys.size() != values->size()) {
    return std::unexpected(Error{
        ErrorCode::Fatal,
        std::format("result counts: driver returned {} keys but {} values",
                    keys.size(), values->size())});
  }
  Counts result;
  result.reserve(keys.size());
  for (std::size_t i = 0; i < keys.size(); ++i) {
    result.emplace(keys[i], static_cast<std::uint64_t>((*values)[i]));
  }
  return result;
}

std::expected<std::vector<std::string>, Error> Job::shots() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->jobGetResults()(rawJob_, JobResultShots, size, value,
                                    sizeRet);
  };
  const auto joined = queryStringProperty(invoke, "result shots");
  if (!joined) {
    return std::unexpected(joined.error());
  }
  return splitCommaSeparated(*joined);
}

std::expected<std::vector<std::complex<double>>, Error>
Job::denseStatevector() const {
  return std::unexpected(
      Error{ErrorCode::NotSupported,
            "dense statevector results are not implemented in this build"});
}

std::expected<std::vector<double>, Error> Job::denseProbabilities() const {
  return std::unexpected(
      Error{ErrorCode::NotSupported,
            "dense probability results are not implemented in this build"});
}

std::expected<std::unordered_map<std::string, std::complex<double>>, Error>
Job::sparseStatevector() const {
  return std::unexpected(
      Error{ErrorCode::NotSupported,
            "sparse statevector results are not implemented in this build"});
}

std::expected<std::unordered_map<std::string, double>, Error>
Job::sparseProbabilities() const {
  return std::unexpected(
      Error{ErrorCode::NotSupported,
            "sparse probability results are not implemented in this build"});
}

} // namespace mqss::submitter
