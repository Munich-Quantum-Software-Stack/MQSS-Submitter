/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <internal/AdapterDescriptor.h>
#include <internal/DeviceProperties.h>
#include <internal/DriverImpl.h>
#include <internal/JobPlacement.h>
#include <internal/PayloadFormat.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Placement.h>
#include <mqss/submitter/ScaledValue.h>
#include <mqss/submitter/Site.h>
#include <mqss/submitter/Version.h>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace mqss::submitter {

namespace {

// QDMI_DEVICE_PROPERTY_T's enumerators, stable across every supported Spec
// Version -- mirrored here, not included from any vendored QDMI header.
// Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int DevicePropertyVersion = 1;
constexpr int DevicePropertyStatus = 2;
constexpr int DevicePropertyLibraryVersion = 3;
constexpr int DevicePropertyQubitsNum = 4;
constexpr int DevicePropertySites = 5;
constexpr int DevicePropertyOperations = 6;
constexpr int DevicePropertyCouplingMap = 7;
constexpr int DevicePropertyNeedsCalibration = 8;
constexpr int DevicePropertyPulseSupport = 9;
constexpr int DevicePropertyMinAtomDistance = 14;
constexpr int DevicePropertySupportedProgramFormats = 15;

// QDMI_DEVICE_STATUS_T's and QDMI_DEVICE_PULSE_SUPPORT_LEVEL_T's first and
// last enumerators: the ranges status() and pulseSupportLevel() accept.
// Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int QdmiDeviceStatusOffline = 0;
constexpr int QdmiDeviceStatusCalibration = 5;
constexpr int QdmiPulseSupportLevelNone = 0;
constexpr int QdmiPulseSupportLevelSiteAndChannel = 3;

// Both casts below rely on these endpoints lining up with the public enums,
// and on the values in between staying contiguous on both sides; the
// *Accepted tests in tests/DeviceAnswerValidationTest.cpp check every one.
static_assert(mqss::protocol::v1::BACKEND_STATUS_OFFLINE ==
              QdmiDeviceStatusOffline + 1);
static_assert(mqss::protocol::v1::BACKEND_STATUS_CALIBRATION ==
              QdmiDeviceStatusCalibration + 1);
static_assert(static_cast<int>(PulseSupportLevel::None) ==
              QdmiPulseSupportLevelNone);
static_assert(static_cast<int>(PulseSupportLevel::SiteAndChannel) ==
              QdmiPulseSupportLevelSiteAndChannel);

// The only QDMI_OPERATION_PROPERTY_T enumerator this file needs, also
// stable across every supported Spec Version. Verified against every
// vendored header in tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int OperationPropertyName = 0;

using internal::circuitFormatForRawPayloadFormat;
using internal::customPropertyId;
using internal::devicePropertyInvoke;
using internal::kDevicePropertyDurationScaleFactor;
using internal::kDevicePropertyDurationUnit;
using internal::kDevicePropertyLengthScaleFactor;
using internal::kDevicePropertyLengthUnit;
using internal::PropertyInvoke;
using internal::queryListProperty;
using internal::queryScaledValue;
using internal::queryScaleFactor;
using internal::queryStringProperty;
using internal::queryTrivialProperty;

} // namespace

std::expected<std::string, Error> Device::deviceVersion() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyVersion);
  return queryStringProperty(invoke, "device version");
}

std::expected<std::string, Error> Device::libraryVersion() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyLibraryVersion);
  return queryStringProperty(invoke, "library version");
}

std::expected<std::vector<Device>, Error> Device::children() const {
  if (!driver_->descriptor().hasChildDevices) {
    return std::unexpected(
        Error{ErrorCode::NotSupported,
              "child Devices need QDMI Spec Version 1.3.1 or later"});
  }
  const auto *record = driver_->findRecord(rawDevice_);
  if (record == nullptr) {
    return std::unexpected(Error{ErrorCode::NotFound,
                                 "Device is not one of its Driver's Devices"});
  }
  if (record->childrenError) {
    return std::unexpected(*record->childrenError);
  }
  std::vector<Device> result;
  result.reserve(record->children.size());
  for (const std::size_t index : record->children) {
    const auto &child = driver_->devices()[index];
    result.push_back(Device{child.name, child.name,
                            static_cast<internal::RawDevice *>(child.rawDevice),
                            driver_});
  }
  return result;
}

std::expected<mqss::protocol::v1::BackendStatus, Error> Device::status() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyStatus);
  const auto raw = queryTrivialProperty<int>(invoke, "device status");
  if (!raw) {
    return std::unexpected(raw.error());
  }
  // QDMI_DEVICE_STATUS_T's enumerators (OFFLINE=0 .. CALIBRATION=5) are each
  // exactly one less than their `BackendStatus` counterpart, which reserves
  // 0 for `BACKEND_STATUS_UNSPECIFIED`. Any other value breaks QDMI's
  // contract and is refused rather than cast.
  if (*raw < QdmiDeviceStatusOffline || *raw > QdmiDeviceStatusCalibration) {
    return std::unexpected(
        Error{ErrorCode::NotSupported,
              std::format("device status: the Driver reported {}, which QDMI "
                          "does not define",
                          *raw)});
  }
  return static_cast<mqss::protocol::v1::BackendStatus>(*raw + 1);
}

std::expected<std::uint64_t, Error> Device::qubitsNum() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyQubitsNum);
  return queryTrivialProperty<std::uint64_t>(invoke, "qubit count");
}

std::expected<std::uint64_t, Error> Device::siteCount() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertySites);
  const auto sites = queryListProperty<void *>(invoke, "sites");
  if (!sites) {
    return std::unexpected(sites.error());
  }
  return sites->size();
}

std::expected<std::vector<Site>, Error> Device::sites() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertySites);
  const auto rawSites = queryListProperty<void *>(invoke, "sites");
  if (!rawSites) {
    return std::unexpected(rawSites.error());
  }
  std::vector<Site> result;
  result.reserve(rawSites->size());
  for (void *rawSite : *rawSites) {
    result.push_back(
        Site{static_cast<internal::RawSite *>(rawSite), rawDevice_, driver_});
  }
  return result;
}

std::expected<std::vector<Operation>, Error> Device::operations() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyOperations);
  const auto rawOperations = queryListProperty<void *>(invoke, "operations");
  if (!rawOperations) {
    return std::unexpected(rawOperations.error());
  }
  std::vector<Operation> result;
  result.reserve(rawOperations->size());
  for (void *rawOperation : *rawOperations) {
    result.push_back(
        Operation{static_cast<internal::RawOperation *>(rawOperation),
                  rawDevice_, driver_});
  }
  return result;
}

std::expected<std::vector<std::string>, Error> Device::operationNames() const {
  const auto listInvoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyOperations);
  const auto operations = queryListProperty<void *>(listInvoke, "operations");
  if (!operations) {
    return std::unexpected(operations.error());
  }

  std::vector<std::string> names;
  names.reserve(operations->size());
  for (void *operation : *operations) {
    const PropertyInvoke nameInvoke =
        [this, operation](std::size_t size, void *value, std::size_t *sizeRet) {
          return driver_->deviceQueryOperationProperty()(
              rawDevice_, operation, 0, nullptr, 0, nullptr,
              OperationPropertyName, size, value, sizeRet);
        };
    auto name = queryStringProperty(nameInvoke, "operation name");
    if (!name) {
      return std::unexpected(name.error());
    }
    names.push_back(std::move(*name));
  }
  return names;
}

std::expected<std::vector<std::pair<std::uint64_t, std::uint64_t>>, Error>
Device::couplingMap() const {
  const auto sitesInvoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertySites);
  const auto sites = queryListProperty<void *>(sitesInvoke, "sites");
  if (!sites) {
    return std::unexpected(sites.error());
  }

  const auto couplingInvoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyCouplingMap);
  const auto coupling =
      queryListProperty<void *>(couplingInvoke, "coupling map");
  if (!coupling) {
    return std::unexpected(coupling.error());
  }

  // Every coupling is a (from, to) pair, so an odd count leaves a Site
  // without its partner.
  if (coupling->size() % 2 != 0) {
    return std::unexpected(
        Error{ErrorCode::Fatal, "coupling map has an unpaired Site entry"});
  }
  std::vector<std::pair<std::uint64_t, std::uint64_t>> result;
  result.reserve(coupling->size() / 2);
  for (std::size_t i = 0; i + 1 < coupling->size(); i += 2) {
    const auto fromIt = std::ranges::find(*sites, (*coupling)[i]);
    const auto toIt = std::ranges::find(*sites, (*coupling)[i + 1]);
    if (fromIt == sites->end() || toIt == sites->end()) {
      return std::unexpected(Error{
          ErrorCode::Fatal,
          "coupling map references a Site not in the Device's Site list"});
    }
    result.emplace_back(static_cast<std::uint64_t>(fromIt - sites->begin()),
                        static_cast<std::uint64_t>(toIt - sites->begin()));
  }
  return result;
}

std::expected<bool, Error> Device::needsCalibration() const {
  const auto invoke = devicePropertyInvoke(rawDevice_, *driver_,
                                           DevicePropertyNeedsCalibration);
  const auto raw =
      queryTrivialProperty<std::uint64_t>(invoke, "needs calibration");
  if (!raw) {
    return std::unexpected(raw.error());
  }
  return *raw != 0;
}

std::expected<PulseSupportLevel, Error> Device::pulseSupportLevel() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyPulseSupport);
  const auto raw = queryTrivialProperty<int>(invoke, "pulse support level");
  if (!raw) {
    return std::unexpected(raw.error());
  }
  // QDMI_DEVICE_PULSE_SUPPORT_LEVEL_T's enumerators (NONE=0 ..
  // SITEANDCHANNEL=3) are declared in exactly the same order as
  // `PulseSupportLevel`. Any other value breaks QDMI's contract and is
  // refused rather than cast.
  if (*raw < QdmiPulseSupportLevelNone ||
      *raw > QdmiPulseSupportLevelSiteAndChannel) {
    return std::unexpected(Error{
        ErrorCode::NotSupported,
        std::format("pulse support level: the Driver reported {}, which QDMI "
                    "does not define",
                    *raw)});
  }
  return static_cast<PulseSupportLevel>(*raw);
}

std::expected<std::string, Error> Device::lengthUnit() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, kDevicePropertyLengthUnit);
  return queryStringProperty(invoke, "length unit");
}

std::expected<double, Error> Device::lengthScaleFactor() const {
  const auto invoke = devicePropertyInvoke(rawDevice_, *driver_,
                                           kDevicePropertyLengthScaleFactor);
  return queryScaleFactor(invoke, "length scale factor");
}

std::expected<std::string, Error> Device::durationUnit() const {
  const auto invoke =
      devicePropertyInvoke(rawDevice_, *driver_, kDevicePropertyDurationUnit);
  return queryStringProperty(invoke, "duration unit");
}

std::expected<double, Error> Device::durationScaleFactor() const {
  const auto invoke = devicePropertyInvoke(rawDevice_, *driver_,
                                           kDevicePropertyDurationScaleFactor);
  return queryScaleFactor(invoke, "duration scale factor");
}

std::expected<ScaledValue<Dimension::Length>, Error>
Device::minAtomDistance() const {
  const auto rawInvoke =
      devicePropertyInvoke(rawDevice_, *driver_, DevicePropertyMinAtomDistance);
  const auto scaleFactorInvoke = devicePropertyInvoke(
      rawDevice_, *driver_, kDevicePropertyLengthScaleFactor);
  const auto unitInvoke =
      devicePropertyInvoke(rawDevice_, *driver_, kDevicePropertyLengthUnit);
  return queryScaledValue<Dimension::Length>(rawInvoke, scaleFactorInvoke,
                                             unitInvoke, "min atom distance");
}

std::expected<std::vector<mqss::protocol::v1::CircuitFormat>, Error>
Device::supportedPayloadFormats() const {
  const auto invoke = devicePropertyInvoke(
      rawDevice_, *driver_, DevicePropertySupportedProgramFormats);
  const auto rawFormats =
      queryListProperty<int>(invoke, "supported payload formats");
  if (!rawFormats) {
    return std::unexpected(rawFormats.error());
  }
  std::vector<mqss::protocol::v1::CircuitFormat> formats;
  formats.reserve(rawFormats->size());
  for (const int raw : *rawFormats) {
    // CUSTOM1 is vendor-defined; interpret it only with the exact marker.
    if (raw == customPropertyId(1)) {
      auto marker = customProperty<std::string>(1);
      if (marker && *marker == "mqss.qir-pulse.draft.v1") {
        formats.push_back(mqss::protocol::v1::CIRCUIT_FORMAT_QIRPULSE_DRAFT_V1);
        continue;
      }
    }
    formats.push_back(circuitFormatForRawPayloadFormat(raw));
  }
  return formats;
}

std::expected<std::uint64_t, Error> Device::queueLength() const {
  if (!driver_->descriptor().hasQueueLength) {
    return std::unexpected(
        Error{ErrorCode::NotSupported,
              "queue length is not available on this Spec Version"});
  }
  const auto invoke = devicePropertyInvoke(
      rawDevice_, *driver_, driver_->descriptor().devicePropertyQueueLength);
  return queryTrivialProperty<std::uint64_t>(invoke, "queue length");
}

template <typename T>
std::expected<T, Error> Device::customProperty(int customPropertyIndex) const {
  const auto invoke = devicePropertyInvoke(
      rawDevice_, *driver_, customPropertyId(customPropertyIndex));
  if constexpr (std::is_same_v<T, std::string>) {
    return queryStringProperty(invoke, "custom property");
  } else {
    return queryTrivialProperty<T>(invoke, "custom property");
  }
}

template std::expected<std::string, Error>
Device::customProperty<std::string>(int) const;
template std::expected<double, Error> Device::customProperty<double>(int) const;
template std::expected<std::uint64_t, Error>
Device::customProperty<std::uint64_t>(int) const;
template std::expected<std::int64_t, Error>
Device::customProperty<std::int64_t>(int) const;

bool Device::supports(Capability capability) const {
  if (driver_ == nullptr) {
    return false;
  }
  const auto &descriptor = driver_->descriptor();
  switch (capability) {
  case Capability::QueueLength:
    return descriptor.hasQueueLength;
  case Capability::QueuePosition:
    return descriptor.hasQueuePosition;
  case Capability::BatchJobs:
    return internal::JobPlacement::supportsBatchJobs(*this);
  case Capability::Reattachment:
    return descriptor.hasReattachment &&
           driver_->sessionRetrieveJobById() != nullptr;
  default:
    return false;
  }
}

std::expected<Job, Error> Device::createJob() const {
  void *rawJob = nullptr;
  const int status = driver_->deviceCreateJob()(rawDevice_, &rawJob);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "create job"});
  }
  Job job{static_cast<internal::RawJob *>(rawJob), driver_};
  // Capability is captured from the trusted selected device, not job input.
  auto formats = supportedPayloadFormats();
  job.pulseDraft_ =
      formats &&
      std::ranges::contains(
          *formats, mqss::protocol::v1::CIRCUIT_FORMAT_QIRPULSE_DRAFT_V1);
  return job;
}

std::expected<Job, Error> Device::createJob(const JobRequest &request) const {
  auto job = createJob();
  if (!job) {
    return job;
  }
  auto payloadSet = job->setPayload(request.format, request.payload);
  if (!payloadSet) {
    return std::unexpected(payloadSet.error());
  }
  auto numShotsSet = job->setNumShots(request.numShots);
  if (!numShotsSet) {
    return std::unexpected(numShotsSet.error());
  }
  return job;
}

// NOLINTBEGIN(performance-unnecessary-value-param) -- public signature.
std::expected<Job, Error> Device::submitJob(const JobRequest &request,
                                            Placement placement) const {
  return internal::JobPlacement::submit(*this, request, placement);
}
// NOLINTEND(performance-unnecessary-value-param)

std::expected<Job, Error> Device::retrieveJob(std::string_view jobId) const {
  if (!driver_->descriptor().hasReattachment ||
      driver_->sessionRetrieveJobById() == nullptr) {
    return std::unexpected(
        Error{ErrorCode::NotSupported,
              "job re-attachment is not available on this Spec Version"});
  }
  const std::string id(jobId);
  void *rawJob = nullptr;
  const int status =
      driver_->sessionRetrieveJobById()(rawDevice_, id.c_str(), &rawJob);
  if (status < 0) {
    return std::unexpected(
        Error{internal::errorCodeForQdmiStatus(status), "retrieve job"});
  }
  return Job{static_cast<internal::RawJob *>(rawJob), driver_,
             /*retrieved=*/true};
}

std::expected<Job, Error>
Device::createBatchJob(std::span<const Job> jobs) const {
  // Checked first, before any QDMI call. Before 1.3.1 QDMI has no batch
  // format, so the request itself is invalid -- unlike a feature a Spec
  // Version merely lacks (queueLength(), retrieveJob()), which is
  // NotSupported.
  if (!driver_->descriptor().hasBatchJobs) {
    return std::unexpected(
        Error{ErrorCode::InvalidArgument,
              "batch Jobs need QDMI Spec Version 1.3.1 or later"});
  }
  // Also checked before any QDMI call: a moved-from Job has no handle to
  // pass, and another Driver's handle means nothing to this Driver.
  for (const Job &job : jobs) {
    if (job.rawJob_ == nullptr || job.driver_ == nullptr) {
      return std::unexpected(Error{ErrorCode::InvalidArgument,
                                   "batch Job: a Job has been moved from"});
    }
    if (job.batchRawJob_ != nullptr) {
      return std::unexpected(
          Error{ErrorCode::InvalidArgument,
                "batch Job: a Job is a ChildBatch Job, which submitJob "
                "already submitted"});
    }
    if (job.driver_ != driver_) {
      return std::unexpected(
          Error{ErrorCode::InvalidArgument,
                "batch Job: a Job belongs to a different Driver"});
    }
  }
  auto batch = createJob();
  if (!batch) {
    return batch;
  }
  std::vector<void *> rawHandles;
  rawHandles.reserve(jobs.size());
  for (const Job &job : jobs) {
    rawHandles.push_back(job.rawJob_);
  }
  std::vector<std::byte> payload(rawHandles.size() * sizeof(void *));
  if (!payload.empty()) {
    std::memcpy(payload.data(), static_cast<const void *>(rawHandles.data()),
                payload.size());
  }
  // setPayload refuses the batch format, so the batch goes through the raw
  // path. The raw value comes from this Spec Version's descriptor, which
  // static_asserts it against the version's own header.
  auto setResult = batch->setRawPayload(
      driver_->descriptor().programFormatBatchJob, payload);
  if (!setResult) {
    return std::unexpected(setResult.error());
  }
  return batch;
}

} // namespace mqss::submitter
