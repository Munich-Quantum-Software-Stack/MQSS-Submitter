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
#include <internal/AdapterDescriptor.h>
#include <internal/DeviceProperties.h>
#include <internal/DriverImpl.h>
#include <internal/PayloadFormat.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/ScaledValue.h>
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

// QDMI_OPERATION_PROPERTY_T's only enumerator this task needs -- also
// stable across every supported Spec Version. Verified against every
// vendored header in tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int OperationPropertyName = 0;

using internal::circuitFormatForRawPayloadFormat;
using internal::customPropertyId;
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
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyVersion, size, value, sizeRet);
  };
  return queryStringProperty(invoke, "device version");
}

std::expected<std::string, Error> Device::libraryVersion() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyLibraryVersion, size, value, sizeRet);
  };
  return queryStringProperty(invoke, "library version");
}

std::expected<mqss::protocol::v1::BackendStatus, Error> Device::status() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyStatus, size, value, sizeRet);
  };
  const auto raw = queryTrivialProperty<int>(invoke, "device status");
  if (!raw) {
    return std::unexpected(raw.error());
  }
  // QDMI_DEVICE_STATUS_T's enumerators (OFFLINE=0 .. CALIBRATION=5) are each
  // exactly one less than their `BackendStatus` counterpart, which reserves
  // 0 for `BACKEND_STATUS_UNSPECIFIED`.
  return static_cast<mqss::protocol::v1::BackendStatus>(*raw + 1);
}

std::expected<std::uint64_t, Error> Device::qubitsNum() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyQubitsNum, size, value, sizeRet);
  };
  return queryTrivialProperty<std::uint64_t>(invoke, "qubit count");
}

std::expected<std::uint64_t, Error> Device::siteCount() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(rawDevice_, DevicePropertySites,
                                                size, value, sizeRet);
  };
  const auto sites = queryListProperty<void *>(invoke, "sites");
  if (!sites) {
    return std::unexpected(sites.error());
  }
  return sites->size();
}

std::expected<std::vector<Site>, Error> Device::sites() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(rawDevice_, DevicePropertySites,
                                                size, value, sizeRet);
  };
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
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyOperations, size, value, sizeRet);
  };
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
  const PropertyInvoke listInvoke = [this](std::size_t size, void *value,
                                           std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyOperations, size, value, sizeRet);
  };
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
  const PropertyInvoke sitesInvoke = [this](std::size_t size, void *value,
                                            std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(rawDevice_, DevicePropertySites,
                                                size, value, sizeRet);
  };
  const auto sites = queryListProperty<void *>(sitesInvoke, "sites");
  if (!sites) {
    return std::unexpected(sites.error());
  }

  const PropertyInvoke couplingInvoke = [this](std::size_t size, void *value,
                                               std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyCouplingMap, size, value, sizeRet);
  };
  const auto coupling =
      queryListProperty<void *>(couplingInvoke, "coupling map");
  if (!coupling) {
    return std::unexpected(coupling.error());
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
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyNeedsCalibration, size, value, sizeRet);
  };
  const auto raw =
      queryTrivialProperty<std::uint64_t>(invoke, "needs calibration");
  if (!raw) {
    return std::unexpected(raw.error());
  }
  return *raw != 0;
}

std::expected<PulseSupportLevel, Error> Device::pulseSupportLevel() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyPulseSupport, size, value, sizeRet);
  };
  const auto raw = queryTrivialProperty<int>(invoke, "pulse support level");
  if (!raw) {
    return std::unexpected(raw.error());
  }
  // QDMI_DEVICE_PULSE_SUPPORT_LEVEL_T's enumerators (NONE=0 ..
  // SITEANDCHANNEL=3) are declared in exactly the same order as
  // `PulseSupportLevel`.
  return static_cast<PulseSupportLevel>(*raw);
}

std::expected<std::string, Error> Device::lengthUnit() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyLengthUnit, size, value, sizeRet);
  };
  return queryStringProperty(invoke, "length unit");
}

std::expected<double, Error> Device::lengthScaleFactor() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyLengthScaleFactor, size, value, sizeRet);
  };
  return queryScaleFactor(invoke, "length scale factor");
}

std::expected<std::string, Error> Device::durationUnit() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyDurationUnit, size, value, sizeRet);
  };
  return queryStringProperty(invoke, "duration unit");
}

std::expected<double, Error> Device::durationScaleFactor() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyDurationScaleFactor, size, value, sizeRet);
  };
  return queryScaleFactor(invoke, "duration scale factor");
}

std::expected<ScaledValue<Dimension::Length>, Error>
Device::minAtomDistance() const {
  const PropertyInvoke rawInvoke = [this](std::size_t size, void *value,
                                          std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertyMinAtomDistance, size, value, sizeRet);
  };
  const PropertyInvoke scaleFactorInvoke = [this](std::size_t size, void *value,
                                                  std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyLengthScaleFactor, size, value, sizeRet);
  };
  const PropertyInvoke unitInvoke = [this](std::size_t size, void *value,
                                           std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyLengthUnit, size, value, sizeRet);
  };
  return queryScaledValue<Dimension::Length>(rawInvoke, scaleFactorInvoke,
                                             unitInvoke, "min atom distance");
}

std::expected<std::vector<mqss::protocol::v1::CircuitFormat>, Error>
Device::supportedPayloadFormats() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, DevicePropertySupportedProgramFormats, size, value,
        sizeRet);
  };
  const auto rawFormats =
      queryListProperty<int>(invoke, "supported payload formats");
  if (!rawFormats) {
    return std::unexpected(rawFormats.error());
  }
  std::vector<mqss::protocol::v1::CircuitFormat> formats;
  formats.reserve(rawFormats->size());
  for (const int raw : *rawFormats) {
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
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, driver_->descriptor().devicePropertyQueueLength, size,
        value, sizeRet);
  };
  return queryTrivialProperty<std::uint64_t>(invoke, "queue length");
}

template <typename T>
std::expected<T, Error> Device::customProperty(int customPropertyIndex) const {
  const PropertyInvoke invoke =
      [this, customPropertyIndex](std::size_t size, void *value,
                                  std::size_t *sizeRet) {
        return driver_->deviceQueryDeviceProperty()(
            rawDevice_, customPropertyId(customPropertyIndex), size, value,
            sizeRet);
      };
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
    return descriptor.hasBatchJobs;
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
  return Job{static_cast<internal::RawJob *>(rawJob), driver_};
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

std::expected<Job, Error> Device::submitJob(const JobRequest &request) const {
  auto job = createJob(request);
  if (!job) {
    return job;
  }
  auto submitted = job->submit();
  if (!submitted) {
    return std::unexpected(submitted.error());
  }
  return job;
}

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
  std::memcpy(payload.data(), static_cast<const void *>(rawHandles.data()),
              payload.size());
  auto setResult =
      batch->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB, payload);
  if (!setResult) {
    return std::unexpected(setResult.error());
  }
  return batch;
}

} // namespace mqss::submitter
