/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <cstdint>
#include <internal/DeviceProperties.h>
#include <internal/DriverImpl.h>
#include <mqss/submitter/ScaledValue.h>
#include <mqss/submitter/Site.h>
#include <optional>
#include <string>

namespace mqss::submitter {

namespace {

// QDMI_SITE_PROPERTY_T's enumerators, stable across every supported Spec
// Version -- mirrored here, not included from any vendored QDMI header.
// Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int SitePropertyIndex = 0;
constexpr int SitePropertyT1 = 1;
constexpr int SitePropertyT2 = 2;
constexpr int SitePropertyName = 3;
constexpr int SitePropertyXCoordinate = 4;
constexpr int SitePropertyYCoordinate = 5;
constexpr int SitePropertyZCoordinate = 6;
constexpr int SitePropertyIsZone = 7;
constexpr int SitePropertyXExtent = 8;
constexpr int SitePropertyYExtent = 9;
constexpr int SitePropertyZExtent = 10;
constexpr int SitePropertyModuleIndex = 11;
constexpr int SitePropertySubmoduleIndex = 12;

using internal::kDevicePropertyDurationScaleFactor;
using internal::kDevicePropertyDurationUnit;
using internal::kDevicePropertyLengthScaleFactor;
using internal::kDevicePropertyLengthUnit;
using internal::PropertyInvoke;
using internal::queryOptionalScaledValue;
using internal::queryOptionalStringProperty;
using internal::queryOptionalTrivialProperty;

} // namespace

std::optional<std::uint64_t> Site::index() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQuerySiteProperty()(
        rawDevice_, rawSite_, SitePropertyIndex, size, value, sizeRet);
  };
  return queryOptionalTrivialProperty<std::uint64_t>(invoke);
}

std::optional<std::string> Site::name() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQuerySiteProperty()(
        rawDevice_, rawSite_, SitePropertyName, size, value, sizeRet);
  };
  return queryOptionalStringProperty(invoke);
}

std::optional<ScaledValue<Dimension::Duration>> Site::t1() const {
  const PropertyInvoke rawInvoke = [this](std::size_t size, void *value,
                                          std::size_t *sizeRet) {
    return driver_->deviceQuerySiteProperty()(
        rawDevice_, rawSite_, SitePropertyT1, size, value, sizeRet);
  };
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
  return queryOptionalScaledValue<Dimension::Duration>(
      rawInvoke, scaleFactorInvoke, unitInvoke);
}

std::optional<ScaledValue<Dimension::Duration>> Site::t2() const {
  const PropertyInvoke rawInvoke = [this](std::size_t size, void *value,
                                          std::size_t *sizeRet) {
    return driver_->deviceQuerySiteProperty()(
        rawDevice_, rawSite_, SitePropertyT2, size, value, sizeRet);
  };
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
  return queryOptionalScaledValue<Dimension::Duration>(
      rawInvoke, scaleFactorInvoke, unitInvoke);
}

namespace {

// Shared by the six length-scaled Site accessors (coordinates, extents),
// each differing only in which QDMI_SITE_PROPERTY_T enumerator it reads and
// its raw wire type: coordinates are `int64_t` (measured relative to an
// origin, so may be negative), extents are `uint64_t`.
template <typename RawT>
std::optional<ScaledValue<Dimension::Length>>
queryLengthProperty(void *rawSite, void *rawDevice,
                    const internal::DriverImpl &driver, int prop) {
  const PropertyInvoke rawInvoke = [&driver, rawDevice, rawSite,
                                    prop](std::size_t size, void *value,
                                          std::size_t *sizeRet) {
    return driver.deviceQuerySiteProperty()(rawDevice, rawSite, prop, size,
                                            value, sizeRet);
  };
  const PropertyInvoke scaleFactorInvoke =
      [&driver, rawDevice](std::size_t size, void *value,
                           std::size_t *sizeRet) {
        return driver.deviceQueryDeviceProperty()(
            rawDevice, kDevicePropertyLengthScaleFactor, size, value, sizeRet);
      };
  const PropertyInvoke unitInvoke = [&driver, rawDevice](std::size_t size,
                                                         void *value,
                                                         std::size_t *sizeRet) {
    return driver.deviceQueryDeviceProperty()(
        rawDevice, kDevicePropertyLengthUnit, size, value, sizeRet);
  };
  return queryOptionalScaledValue<Dimension::Length, RawT>(
      rawInvoke, scaleFactorInvoke, unitInvoke);
}

} // namespace

std::optional<ScaledValue<Dimension::Length>> Site::xCoordinate() const {
  return queryLengthProperty<std::int64_t>(rawSite_, rawDevice_, *driver_,
                                           SitePropertyXCoordinate);
}

std::optional<ScaledValue<Dimension::Length>> Site::yCoordinate() const {
  return queryLengthProperty<std::int64_t>(rawSite_, rawDevice_, *driver_,
                                           SitePropertyYCoordinate);
}

std::optional<ScaledValue<Dimension::Length>> Site::zCoordinate() const {
  return queryLengthProperty<std::int64_t>(rawSite_, rawDevice_, *driver_,
                                           SitePropertyZCoordinate);
}

std::optional<bool> Site::isZone() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQuerySiteProperty()(
        rawDevice_, rawSite_, SitePropertyIsZone, size, value, sizeRet);
  };
  return queryOptionalTrivialProperty<bool>(invoke);
}

std::optional<ScaledValue<Dimension::Length>> Site::xExtent() const {
  return queryLengthProperty<std::uint64_t>(rawSite_, rawDevice_, *driver_,
                                            SitePropertyXExtent);
}

std::optional<ScaledValue<Dimension::Length>> Site::yExtent() const {
  return queryLengthProperty<std::uint64_t>(rawSite_, rawDevice_, *driver_,
                                            SitePropertyYExtent);
}

std::optional<ScaledValue<Dimension::Length>> Site::zExtent() const {
  return queryLengthProperty<std::uint64_t>(rawSite_, rawDevice_, *driver_,
                                            SitePropertyZExtent);
}

std::optional<std::uint64_t> Site::moduleIndex() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQuerySiteProperty()(
        rawDevice_, rawSite_, SitePropertyModuleIndex, size, value, sizeRet);
  };
  return queryOptionalTrivialProperty<std::uint64_t>(invoke);
}

std::optional<std::uint64_t> Site::submoduleIndex() const {
  const PropertyInvoke invoke = [this](std::size_t size, void *value,
                                       std::size_t *sizeRet) {
    return driver_->deviceQuerySiteProperty()(
        rawDevice_, rawSite_, SitePropertySubmoduleIndex, size, value, sizeRet);
  };
  return queryOptionalTrivialProperty<std::uint64_t>(invoke);
}

} // namespace mqss::submitter
