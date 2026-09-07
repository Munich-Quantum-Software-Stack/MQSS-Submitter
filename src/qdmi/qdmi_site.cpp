/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "qdmi.hpp"

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

MQSS_SHIM_NS_BEGIN

std::expected<size_t, qdmi::Error> qdmi::Site::get_id() const {
  size_t id{};
  return callFunc(dispatch->deviceQuerySiteProperty, "Failed to query site ID",
                  device, site, QDMI_SITE_PROPERTY_INDEX, sizeof(size_t), &id,
                  nullptr)
      .transform([&id] { return id; });
}

std::expected<double, qdmi::Error> qdmi::Site::get_t1() const {
  uint64_t t1{};
  return callFunc(dispatch->deviceQuerySiteProperty, "Failed to query site T1",
                  device, site, QDMI_SITE_PROPERTY_T1, sizeof(uint64_t), &t1,
                  nullptr)
      .transform([&t1] {
        const double scale_factor = 1.0;
        return static_cast<double>(t1) * scale_factor;
      });
}

std::expected<double, qdmi::Error> qdmi::Site::get_t2() const {
  uint64_t t2{};
  return callFunc(dispatch->deviceQuerySiteProperty, "Failed to query site T2",
                  device, site, QDMI_SITE_PROPERTY_T2, sizeof(uint64_t), &t2,
                  nullptr)
      .transform([&t2] {
        // The device's duration scale factor is not reachable from a Site;
        // this stays 1.0, exactly as it did before the expected conversion.
        const double scale_factor = 1.0;
        return static_cast<double>(t2) * scale_factor;
      });
}

std::expected<std::string, qdmi::Error> qdmi::Site::get_name() const {
  size_t size_ret{};
  if (auto sized =
          callFunc(dispatch->deviceQuerySiteProperty,
                   "Failed to query site name size", device, site,
                   QDMI_SITE_PROPERTY_NAME, std::size_t{0}, nullptr, &size_ret);
      !sized) {
    return std::unexpected(sized.error());
  }

  std::vector<char> value(size_ret);
  if (auto queried =
          callFunc(dispatch->deviceQuerySiteProperty,
                   "Failed to query site name", device, site,
                   QDMI_SITE_PROPERTY_NAME, size_ret, value.data(), nullptr);
      !queried) {
    return std::unexpected(queried.error());
  }

  return std::string(value.data());
}

// ============================================================================
// Module and Submodule Index
//
// These query optional properties and report a default rather than an error
// when the device does not implement them, which is the behaviour they had
// before the expected conversion and is deliberately preserved: an absent
// optional property is not a device failure.
// ============================================================================

uint64_t qdmi::Site::get_module_index() const {
  uint64_t index = 0;
  int ret = dispatch->deviceQuerySiteProperty(
      device, site, QDMI_SITE_PROPERTY_MODULEINDEX, sizeof(uint64_t), &index,
      nullptr);

  if (ret != QDMI_SUCCESS) {
    return 0; // Default if not supported
  }
  return index;
}

uint64_t qdmi::Site::get_submodule_index() const {
  uint64_t index = 0;
  int ret = dispatch->deviceQuerySiteProperty(
      device, site, QDMI_SITE_PROPERTY_SUBMODULEINDEX, sizeof(uint64_t), &index,
      nullptr);

  if (ret != QDMI_SUCCESS) {
    return 0; // Default if not supported
  }
  return index;
}

int64_t qdmi::Site::get_x_coordinate() const {
  int64_t coord = 0;
  int ret = dispatch->deviceQuerySiteProperty(device, site,
                                              QDMI_SITE_PROPERTY_XCOORDINATE,
                                              sizeof(int64_t), &coord, nullptr);

  return (ret == QDMI_SUCCESS) ? coord : 0;
}

int64_t qdmi::Site::get_y_coordinate() const {
  int64_t coord = 0;
  int ret = dispatch->deviceQuerySiteProperty(device, site,
                                              QDMI_SITE_PROPERTY_YCOORDINATE,
                                              sizeof(int64_t), &coord, nullptr);

  return (ret == QDMI_SUCCESS) ? coord : 0;
}

int64_t qdmi::Site::get_z_coordinate() const {
  int64_t coord = 0;
  int ret = dispatch->deviceQuerySiteProperty(device, site,
                                              QDMI_SITE_PROPERTY_ZCOORDINATE,
                                              sizeof(int64_t), &coord, nullptr);

  return (ret == QDMI_SUCCESS) ? coord : 0;
}

bool qdmi::Site::is_zone() const {
  uint64_t is_zone = 0;
  int ret =
      dispatch->deviceQuerySiteProperty(device, site, QDMI_SITE_PROPERTY_ISZONE,
                                        sizeof(uint64_t), &is_zone, nullptr);

  return (ret == QDMI_SUCCESS) && (is_zone != 0);
}

uint64_t qdmi::Site::get_x_extent() const {
  uint64_t extent = 0;
  int ret = dispatch->deviceQuerySiteProperty(
      device, site, QDMI_SITE_PROPERTY_XEXTENT, sizeof(uint64_t), &extent,
      nullptr);

  return (ret == QDMI_SUCCESS) ? extent : 0;
}

uint64_t qdmi::Site::get_y_extent() const {
  uint64_t extent = 0;
  int ret = dispatch->deviceQuerySiteProperty(
      device, site, QDMI_SITE_PROPERTY_YEXTENT, sizeof(uint64_t), &extent,
      nullptr);

  return (ret == QDMI_SUCCESS) ? extent : 0;
}

uint64_t qdmi::Site::get_z_extent() const {
  uint64_t extent = 0;
  int ret = dispatch->deviceQuerySiteProperty(
      device, site, QDMI_SITE_PROPERTY_ZEXTENT, sizeof(uint64_t), &extent,
      nullptr);

  return (ret == QDMI_SUCCESS) ? extent : 0;
}

MQSS_SHIM_NS_END
