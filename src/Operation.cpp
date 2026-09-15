/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <cstdint>
#include <internal/DeviceProperties.h>
#include <internal/DriverImpl.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Operation.h>
#include <mqss/submitter/ScaledValue.h>
#include <mqss/submitter/Site.h>
#include <span>
#include <string>
#include <vector>

namespace mqss::submitter {

namespace {

// QDMI_OPERATION_PROPERTY_T's enumerators, stable across every supported
// Spec Version -- mirrored here, not included from any vendored QDMI
// header. Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int OperationPropertyName = 0;
constexpr int OperationPropertyQubitsNum = 1;
constexpr int OperationPropertyParametersNum = 2;
constexpr int OperationPropertyDuration = 3;
constexpr int OperationPropertyFidelity = 4;
constexpr int OperationPropertyInteractionRadius = 5;
constexpr int OperationPropertyBlockingRadius = 6;
constexpr int OperationPropertyIdlingFidelity = 7;
constexpr int OperationPropertyIsZoned = 8;
constexpr int OperationPropertySites = 9;
constexpr int OperationPropertyMeanShuttlingSpeed = 10;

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

std::vector<void *>
Operation::rawSiteHandles(std::span<const Site> siteSet) const {
  std::vector<void *> rawSites;
  rawSites.reserve(siteSet.size());
  for (const Site &site : siteSet) {
    rawSites.push_back(site.rawSite_);
  }
  return rawSites;
}

namespace {

// Builds the `PropertyInvoke` for one `QDMI_device_query_operation_property`
// call scoped to `rawSites` (never passes parameter values), shared by
// every accessor below.
PropertyInvoke operationPropertyInvoke(void *rawOperation, void *rawDevice,
                                       const internal::DriverImpl &driver,
                                       int prop,
                                       const std::vector<void *> &rawSites) {
  return [&driver, rawDevice, rawOperation, prop,
          &rawSites](std::size_t size, void *value, std::size_t *sizeRet) {
    return driver.deviceQueryOperationProperty()(
        rawDevice, rawOperation, rawSites.size(),
        rawSites.empty() ? nullptr : rawSites.data(), 0, nullptr, prop, size,
        value, sizeRet);
  };
}

} // namespace

std::expected<std::string, Error>
Operation::name(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  return queryStringProperty(
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyName, rawSites),
      "operation name");
}

std::expected<std::uint64_t, Error>
Operation::operandSiteCount(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  return queryTrivialProperty<std::uint64_t>(
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyQubitsNum, rawSites),
      "operation operand site count");
}

std::expected<std::uint64_t, Error>
Operation::parametersNum(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  return queryTrivialProperty<std::uint64_t>(
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyParametersNum, rawSites),
      "operation parameter count");
}

std::expected<ScaledValue<Dimension::Duration>, Error>
Operation::duration(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  const PropertyInvoke rawInvoke = operationPropertyInvoke(
      rawOperation_, rawDevice_, *driver_, OperationPropertyDuration, rawSites);
  const PropertyInvoke scaleFactorInvoke = [this](std::size_t size, void *value,
                                                  std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyDurationScaleFactor, size, value, sizeRet);
  };
  const PropertyInvoke unitInvoke = [this](std::size_t size, void *value,
                                           std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyDurationUnit, size, value, sizeRet);
  };
  return queryScaledValue<Dimension::Duration>(
      rawInvoke, scaleFactorInvoke, unitInvoke, "operation duration");
}

std::expected<double, Error>
Operation::fidelity(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  return queryTrivialProperty<double>(
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyFidelity, rawSites),
      "operation fidelity");
}

std::expected<ScaledValue<Dimension::Length>, Error>
Operation::interactionRadius(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  const PropertyInvoke rawInvoke =
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyInteractionRadius, rawSites);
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
  return queryScaledValue<Dimension::Length>(
      rawInvoke, scaleFactorInvoke, unitInvoke, "operation interaction radius");
}

std::expected<ScaledValue<Dimension::Length>, Error>
Operation::blockingRadius(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  const PropertyInvoke rawInvoke =
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyBlockingRadius, rawSites);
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
  return queryScaledValue<Dimension::Length>(
      rawInvoke, scaleFactorInvoke, unitInvoke, "operation blocking radius");
}

std::expected<double, Error>
Operation::idlingFidelity(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  return queryTrivialProperty<double>(
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyIdlingFidelity, rawSites),
      "operation idling fidelity");
}

std::expected<bool, Error>
Operation::isZoned(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  return queryTrivialProperty<bool>(
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyIsZoned, rawSites),
      "operation is-zoned flag");
}

std::expected<std::vector<Site>, Error>
Operation::sites(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  const auto rawApplicableSites = queryListProperty<void *>(
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertySites, rawSites),
      "operation sites");
  if (!rawApplicableSites) {
    return std::unexpected(rawApplicableSites.error());
  }
  std::vector<Site> result;
  result.reserve(rawApplicableSites->size());
  for (void *rawSite : *rawApplicableSites) {
    result.push_back(
        Site{static_cast<internal::RawSite *>(rawSite), rawDevice_, driver_});
  }
  return result;
}

std::expected<ScaledValue<Dimension::Speed>, Error>
Operation::meanShuttlingSpeed(std::span<const Site> siteSet) const {
  const auto rawSites = rawSiteHandles(siteSet);
  const auto raw = queryTrivialProperty<std::uint64_t>(
      operationPropertyInvoke(rawOperation_, rawDevice_, *driver_,
                              OperationPropertyMeanShuttlingSpeed, rawSites),
      "operation mean shuttling speed");
  if (!raw) {
    return std::unexpected(raw.error());
  }
  const PropertyInvoke lengthScaleFactorInvoke =
      [this](std::size_t size, void *value, std::size_t *sizeRet) {
        return driver_->deviceQueryDeviceProperty()(
            rawDevice_, kDevicePropertyLengthScaleFactor, size, value, sizeRet);
      };
  const auto lengthScaleFactor =
      queryScaleFactor(lengthScaleFactorInvoke, "length scale factor");
  if (!lengthScaleFactor) {
    return std::unexpected(lengthScaleFactor.error());
  }
  const PropertyInvoke durationScaleFactorInvoke =
      [this](std::size_t size, void *value, std::size_t *sizeRet) {
        return driver_->deviceQueryDeviceProperty()(
            rawDevice_, kDevicePropertyDurationScaleFactor, size, value,
            sizeRet);
      };
  const auto durationScaleFactor =
      queryScaleFactor(durationScaleFactorInvoke, "duration scale factor");
  if (!durationScaleFactor) {
    return std::unexpected(durationScaleFactor.error());
  }
  const PropertyInvoke lengthUnitInvoke = [this](std::size_t size, void *value,
                                                 std::size_t *sizeRet) {
    return driver_->deviceQueryDeviceProperty()(
        rawDevice_, kDevicePropertyLengthUnit, size, value, sizeRet);
  };
  auto lengthUnit = queryStringProperty(lengthUnitInvoke, "length unit");
  if (!lengthUnit) {
    return std::unexpected(lengthUnit.error());
  }
  const PropertyInvoke durationUnitInvoke =
      [this](std::size_t size, void *value, std::size_t *sizeRet) {
        return driver_->deviceQueryDeviceProperty()(
            rawDevice_, kDevicePropertyDurationUnit, size, value, sizeRet);
      };
  auto durationUnit = queryStringProperty(durationUnitInvoke, "duration unit");
  if (!durationUnit) {
    return std::unexpected(durationUnit.error());
  }
  return ScaledValue<Dimension::Speed>{
      static_cast<double>(*raw), *lengthScaleFactor / *durationScaleFactor,
      *lengthUnit + "/" + *durationUnit};
}

} // namespace mqss::submitter
