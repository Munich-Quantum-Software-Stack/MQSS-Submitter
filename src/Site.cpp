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

using internal::devicePropertyInvoke;
using internal::kDevicePropertyDurationScaleFactor;
using internal::kDevicePropertyDurationUnit;
using internal::kDevicePropertyLengthScaleFactor;
using internal::kDevicePropertyLengthUnit;
using internal::PropertyInvoke;
using internal::queryOptionalScaledValue;
using internal::queryOptionalStringProperty;
using internal::queryOptionalTrivialProperty;

// These callables borrow the Driver and are consumed within each accessor.
PropertyInvoke sitePropertyInvoke(void *rawSite, void *rawDevice,
                                  const internal::DriverImpl &driver,
                                  int property) {
  return [&driver, rawDevice, rawSite, property](std::size_t size, void *value,
                                                 std::size_t *sizeRet) {
    return driver.deviceQuerySiteProperty()(rawDevice, rawSite, property, size,
                                            value, sizeRet);
  };
}

// No default RawT: every caller names its wire type, since coordinates use
// signed values while extents and durations use unsigned ones.
template <Dimension D, typename RawT>
std::optional<ScaledValue<D>>
queryScaledSiteProperty(void *rawSite, void *rawDevice,
                        const internal::DriverImpl &driver, int property) {
  static_assert(D == Dimension::Length || D == Dimension::Duration);
  constexpr int scaleFactorProperty = D == Dimension::Length
                                          ? kDevicePropertyLengthScaleFactor
                                          : kDevicePropertyDurationScaleFactor;
  constexpr int unitProperty = D == Dimension::Length
                                   ? kDevicePropertyLengthUnit
                                   : kDevicePropertyDurationUnit;
  return queryOptionalScaledValue<D, RawT>(
      sitePropertyInvoke(rawSite, rawDevice, driver, property),
      devicePropertyInvoke(rawDevice, driver, scaleFactorProperty),
      devicePropertyInvoke(rawDevice, driver, unitProperty));
}

} // namespace

std::optional<std::uint64_t> Site::index() const {
  return queryOptionalTrivialProperty<std::uint64_t>(
      sitePropertyInvoke(rawSite_, rawDevice_, *driver_, SitePropertyIndex));
}

std::optional<std::string> Site::name() const {
  return queryOptionalStringProperty(
      sitePropertyInvoke(rawSite_, rawDevice_, *driver_, SitePropertyName));
}

std::optional<ScaledValue<Dimension::Duration>> Site::t1() const {
  return queryScaledSiteProperty<Dimension::Duration, std::uint64_t>(
      rawSite_, rawDevice_, *driver_, SitePropertyT1);
}

std::optional<ScaledValue<Dimension::Duration>> Site::t2() const {
  return queryScaledSiteProperty<Dimension::Duration, std::uint64_t>(
      rawSite_, rawDevice_, *driver_, SitePropertyT2);
}

std::optional<ScaledValue<Dimension::Length>> Site::xCoordinate() const {
  return queryScaledSiteProperty<Dimension::Length, std::int64_t>(
      rawSite_, rawDevice_, *driver_, SitePropertyXCoordinate);
}

std::optional<ScaledValue<Dimension::Length>> Site::yCoordinate() const {
  return queryScaledSiteProperty<Dimension::Length, std::int64_t>(
      rawSite_, rawDevice_, *driver_, SitePropertyYCoordinate);
}

std::optional<ScaledValue<Dimension::Length>> Site::zCoordinate() const {
  return queryScaledSiteProperty<Dimension::Length, std::int64_t>(
      rawSite_, rawDevice_, *driver_, SitePropertyZCoordinate);
}

std::optional<bool> Site::isZone() const {
  return queryOptionalTrivialProperty<bool>(
      sitePropertyInvoke(rawSite_, rawDevice_, *driver_, SitePropertyIsZone));
}

std::optional<ScaledValue<Dimension::Length>> Site::xExtent() const {
  return queryScaledSiteProperty<Dimension::Length, std::uint64_t>(
      rawSite_, rawDevice_, *driver_, SitePropertyXExtent);
}

std::optional<ScaledValue<Dimension::Length>> Site::yExtent() const {
  return queryScaledSiteProperty<Dimension::Length, std::uint64_t>(
      rawSite_, rawDevice_, *driver_, SitePropertyYExtent);
}

std::optional<ScaledValue<Dimension::Length>> Site::zExtent() const {
  return queryScaledSiteProperty<Dimension::Length, std::uint64_t>(
      rawSite_, rawDevice_, *driver_, SitePropertyZExtent);
}

std::optional<std::uint64_t> Site::moduleIndex() const {
  return queryOptionalTrivialProperty<std::uint64_t>(sitePropertyInvoke(
      rawSite_, rawDevice_, *driver_, SitePropertyModuleIndex));
}

std::optional<std::uint64_t> Site::submoduleIndex() const {
  return queryOptionalTrivialProperty<std::uint64_t>(sitePropertyInvoke(
      rawSite_, rawDevice_, *driver_, SitePropertySubmoduleIndex));
}

} // namespace mqss::submitter
