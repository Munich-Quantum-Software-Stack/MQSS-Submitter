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
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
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

// QDMI_JOB_PROPERTY_T's enumerators that are identical in every supported
// Spec Version. QUEUEPOSITION (1.3.3+) is not among them: it comes from the
// Adapter descriptor. Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int JobPropertyId = 0;
constexpr int JobPropertyProgramFormat = 1;
constexpr int JobPropertyProgram = 2;
constexpr int JobPropertyShotsNum = 3;

// QDMI_JOB_STATUS_T's enumerators, declared in exactly the same order as
// `JobStatus` (Created=0 .. Failed=6). Verified against every vendored
// header in tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int QdmiJobStatusCreated = 0;
constexpr int QdmiJobStatusFailed = 6;

// QDMI_JOB_RESULT_T's enumerators this build implements, stable across every
// supported Spec Version -- mirrored here, not included from any vendored
// QDMI header. The six statevector and probability enumerators are never
// sent: their accessors fail with NotSupported without calling into QDMI.
// Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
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
  if (driver_ == nullptr) {
    return;
  }
  if (batchRawJob_ != nullptr) {
    driver_->jobFree()(batchRawJob_);
  }
  if (rawJob_ != nullptr) {
    driver_->jobFree()(rawJob_);
  }
}

Job::Job(Job &&other) noexcept
    : rawJob_(std::exchange(other.rawJob_, nullptr)),
      batchRawJob_(std::exchange(other.batchRawJob_, nullptr)),
      driver_(std::move(other.driver_)), retrieved_(other.retrieved_),
      pulseDraft_(other.pulseDraft_),
      ready_(std::exchange(other.ready_, false)),
      workflow_(std::exchange(other.workflow_, std::nullopt)) {}

Job &Job::operator=(Job &&other) noexcept {
  if (this != &other) {
    freeRawJob();
    rawJob_ = std::exchange(other.rawJob_, nullptr);
    batchRawJob_ = std::exchange(other.batchRawJob_, nullptr);
    driver_ = std::move(other.driver_);
    retrieved_ = other.retrieved_;
    pulseDraft_ = other.pulseDraft_;
    ready_ = std::exchange(other.ready_, false);
    workflow_ = std::exchange(other.workflow_, std::nullopt);
  }
  return *this;
}

Job::~Job() { freeRawJob(); }

Job Job::childBatch(Job &member, Job &batch) noexcept {
  Job pair{std::exchange(member.rawJob_, nullptr), std::move(member.driver_)};
  pair.batchRawJob_ = std::exchange(batch.rawJob_, nullptr);
  const bool memberReady = std::exchange(member.ready_, false);
  const bool batchReady = std::exchange(batch.ready_, false);
  pair.ready_ = memberReady && batchReady;
  pair.pulseDraft_ = member.pulseDraft_;
  pair.workflow_ = Workflow::ChildBatch;
  return pair;
}

std::expected<std::string, Error> Job::id() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->jobQueryProperty()(controlJob(), JobPropertyId, size, value,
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
  if (batchRawJob_ != nullptr) {
    return std::unexpected(Error{ErrorCode::BadState,
                                 "cannot set payload on a ChildBatch Job: "
                                 "submitJob already submitted it"});
  }
  // A batch Payload is a list of Job handles that the Driver may dereference;
  // caller-supplied bytes would be read as handles. Only
  // Device::createBatchJob builds one, through setRawPayload.
  if (format == mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB) {
    return std::unexpected(
        Error{ErrorCode::InvalidArgument,
              "payload format BATCHJOB is set by Device::createBatchJob, not "
              "by setPayload"});
  }
  // The format is textual, but CUSTOM1 must never be given a global meaning.
  if (format == mqss::protocol::v1::CIRCUIT_FORMAT_QIRPULSE_DRAFT_V1) {
    if (!pulseDraft_ || payload.empty()) {
      return std::unexpected(Error{ErrorCode::NotSupported,
                                   "device does not accept draft QIR Pulse"});
    }
    auto terminated = payload;
    if (terminated.back() != std::byte{0}) {
      terminated.push_back(std::byte{0});
    }
    return setRawPayload(999999995, terminated);
  }
  const auto rawFormat = internal::rawPayloadFormatForCircuitFormat(format);
  if (!rawFormat) {
    return std::unexpected(
        Error{ErrorCode::InvalidArgument,
              "payload format has no QDMI counterpart to set"});
  }
  // QDMI textual programs are passed as NUL-terminated strings.
  // Preserve empty payloads so the Driver can decide whether to accept them.
  if (internal::isTextualRawPayloadFormat(*rawFormat) && !payload.empty() &&
      payload.back() != std::byte{0}) {
    auto terminatedPayload = payload;
    terminatedPayload.push_back(std::byte{0});
    return setRawPayload(*rawFormat, terminatedPayload);
  }
  return setRawPayload(*rawFormat, payload);
}

std::expected<void, Error> Job::setRawFormat(int rawFormat) {
  ready_ = false;
  const int status = driver_->jobSetParameter()(
      rawJob_, JobParameterProgramFormat, sizeof(rawFormat), &rawFormat);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "payload format"});
  }
  return {};
}

std::expected<void, Error>
Job::setRawProgram(const std::vector<std::byte> &payload) {
  ready_ = false;
  // An empty vector's data() is usually null, which QDMI reads as a support
  // probe that sets nothing. Pass a non-null pointer instead, so the Driver
  // sees an empty PROGRAM and decides.
  static constexpr std::byte EmptyProgram{};
  const void *programValue = payload.empty()
                                 ? static_cast<const void *>(&EmptyProgram)
                                 : static_cast<const void *>(payload.data());
  const int programStatus = driver_->jobSetParameter()(
      rawJob_, JobParameterProgram, payload.size(), programValue);
  if (programStatus < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(programStatus), "payload"});
  }
  ready_ = true;
  return {};
}

std::expected<void, Error>
Job::setRawPayload(int rawFormat, const std::vector<std::byte> &payload) {
  if (auto formatSet = setRawFormat(rawFormat); !formatSet) {
    return formatSet;
  }
  return setRawProgram(payload);
}

std::expected<void, Error> Job::setNumShots(std::uint64_t numShots) {
  if (retrieved_) {
    return std::unexpected(
        Error{ErrorCode::BadState,
              "cannot set shot count on a re-attached job: QDMI forbids "
              "setting parameters on a retrieved job"});
  }
  if (batchRawJob_ != nullptr) {
    return std::unexpected(Error{ErrorCode::BadState,
                                 "cannot set shot count on a ChildBatch "
                                 "Job: submitJob already submitted it"});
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
  if (batchRawJob_ != nullptr) {
    return std::unexpected(Error{
        ErrorCode::BadState,
        "cannot submit a ChildBatch Job: submitJob already submitted it"});
  }
  return submitControlJob();
}

std::expected<void, Error> Job::submitControlJob() {
  if (!ready_) {
    return std::unexpected(Error{ErrorCode::BadState,
                                 "job submit: the Job's Payload is not "
                                 "set, or its most recent update failed"});
  }
  const int status = driver_->jobSubmit()(controlJob());
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "job submit"});
  }
  return {};
}

std::expected<JobStatus, Error> Job::status() const {
  int rawStatus = QdmiJobStatusCreated;
  const int status = driver_->jobCheck()(controlJob(), &rawStatus);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "job status"});
  }
  // QDMI_JOB_STATUS_T's enumerators (CREATED=0 .. FAILED=6) are declared
  // in exactly the same order as `JobStatus`. Any other value breaks QDMI's
  // contract and is refused rather than cast.
  if (rawStatus < QdmiJobStatusCreated || rawStatus > QdmiJobStatusFailed) {
    return std::unexpected(
        Error{ErrorCode::NotSupported,
              std::format("job status: the Driver reported {}, which QDMI "
                          "does not define",
                          rawStatus)});
  }
  return static_cast<JobStatus>(rawStatus);
}

std::expected<void, Error> Job::cancel() {
  const int status = driver_->jobCancel()(controlJob());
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
  const int waitStatus = driver_->jobWait()(
      controlJob(), static_cast<std::size_t>(timeout.count()));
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
        controlJob(), driver_->descriptor().jobPropertyQueuePosition, size,
        value, sizeRet);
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
  if (pulseDraft_ && *raw == 999999995) {
    return mqss::protocol::v1::CIRCUIT_FORMAT_QIRPULSE_DRAFT_V1;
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
