/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "qdmi.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <iostream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

MQSS_SHIM_NS_BEGIN

// Specialization for size_t
template <>
auto qdmi::Device::query_property<size_t>(QDMI_Device_Property property,
                                          std::string_view context) const {
  size_t value{};
  return callFunc(dispatch->deviceQueryDeviceProperty, context, device,
                  property, sizeof(size_t), &value, nullptr)
      .transform([value] { return value; });
}

template <typename T>
auto qdmi::Device::query_property(QDMI_Device_Property property,
                                  std::string_view context) const {
  size_t size_ret{};
  if (auto sized =
          callFunc(dispatch->deviceQueryDeviceProperty, context, device,
                   property, std::size_t{0}, nullptr, &size_ret);
      !sized) {
    return std::expected<std::vector<T>, Error>{std::unexpect, sized.error()};
  }

  std::vector<T> value(size_ret / sizeof(T));
  // A property that is legitimately empty (a single-qubit device's coupling
  // map, say) must not be queried a second time: size 0 with a null buffer and
  // a null size_ret is not a combination QDMI accepts, and a driver answering
  // it with QDMI_ERROR_INVALIDARGUMENT would turn an empty property into a
  // device failure. Job::query_property and Job::get_results guard this the
  // same way.
  if (!value.empty()) {
    if (auto queried = callFunc(dispatch->deviceQueryDeviceProperty, context,
                                device, property, size_ret,
                                static_cast<void *>(value.data()), nullptr);
        !queried) {
      return std::expected<std::vector<T>, Error>{std::unexpect,
                                                  queried.error()};
    }
  }

  return std::expected<std::vector<T>, Error>{std::move(value)};
}

namespace {
/// @brief Turn a queried char buffer into a string, propagating a failure.
/// @param queried The result of a char-typed device property query.
/// @return The NUL-terminated string it holds, or the query's own error.
std::expected<std::string, qdmi::Error>
asString(const std::expected<std::vector<char>, qdmi::Error> &queried) {
  if (!queried) {
    return std::unexpected(queried.error());
  }
  // Not std::string(data()): an empty property has a null data() pointer, and
  // a driver that fills the buffer without a terminator would run the
  // constructor off the end. Stop at the first NUL, or at the end.
  const auto &chars = *queried;
  const auto end = std::ranges::find(chars, '\0');
  return std::string(chars.begin(), end);
}
} // namespace

std::expected<std::string, qdmi::Error> qdmi::Device::get_name() const {
  return asString(query_property<char>(QDMI_DEVICE_PROPERTY_NAME,
                                       "Failed to query device name"));
}

std::expected<std::string, qdmi::Error> qdmi::Device::get_version() const {
  return asString(query_property<char>(QDMI_DEVICE_PROPERTY_VERSION,
                                       "Failed to query device version"));
}

std::expected<size_t, qdmi::Error> qdmi::Device::get_status() const {
  return query_property<size_t>(QDMI_DEVICE_PROPERTY_STATUS,
                                "Failed to query device status");
}

std::expected<std::string, qdmi::Error>
qdmi::Device::get_library_version() const {
  return asString(
      query_property<char>(QDMI_DEVICE_PROPERTY_LIBRARYVERSION,
                           "Failed to query device library version"));
}

std::expected<size_t, qdmi::Error> qdmi::Device::get_num_qubits() const {
  return query_property<size_t>(QDMI_DEVICE_PROPERTY_QUBITSNUM,
                                "Failed to query device num qubits");
}

std::expected<std::vector<qdmi::Site>, qdmi::Error>
qdmi::Device::get_sites() const {
  auto sites_v = query_property<QDMI_Site>(QDMI_DEVICE_PROPERTY_SITES,
                                           "Failed to query device sites");
  if (!sites_v) {
    return std::unexpected(sites_v.error());
  }
  std::vector<qdmi::Site> sites;
  sites.reserve(sites_v->size());
  for (auto site : *sites_v) {
    sites.emplace_back(device, site, dispatch);
  }
  return sites;
}

std::expected<std::vector<qdmi::Operation>, qdmi::Error>
qdmi::Device::get_operations() const {
  auto operations_v = query_property<QDMI_Operation>(
      QDMI_DEVICE_PROPERTY_OPERATIONS, "Failed to query device operations");
  if (!operations_v) {
    return std::unexpected(operations_v.error());
  }
  std::vector<qdmi::Operation> operations;
  operations.reserve(operations_v->size());
  for (auto operation : *operations_v) {
    operations.emplace_back(device, operation, dispatch);
  }
  return operations;
}

std::expected<std::vector<std::pair<qdmi::Site, qdmi::Site>>, qdmi::Error>
qdmi::Device::get_coupling_map() const {
  auto coupling_map_v = query_property<std::pair<QDMI_Site, QDMI_Site>>(
      QDMI_DEVICE_PROPERTY_COUPLINGMAP, "Failed to query device coupling map");
  if (!coupling_map_v) {
    return std::unexpected(coupling_map_v.error());
  }
  std::vector<std::pair<qdmi::Site, qdmi::Site>> coupling_map;
  coupling_map.reserve(coupling_map_v->size());
  for (const auto &pair : *coupling_map_v) {
    coupling_map.emplace_back(
        std::piecewise_construct,
        std::forward_as_tuple(device, pair.first, dispatch),
        std::forward_as_tuple(device, pair.second, dispatch));
  }
  return coupling_map;
}

std::expected<bool, qdmi::Error> qdmi::Device::needs_calibration() const {
  return query_property<size_t>(QDMI_DEVICE_PROPERTY_NEEDSCALIBRATION,
                                "Failed to query device calibration status")
      .transform([](size_t value) { return static_cast<bool>(value); });
}

std::expected<std::vector<QDMI_Program_Format>, qdmi::Error>
qdmi::Device::get_supported_program_formats() const {
  return query_property<QDMI_Program_Format>(
      QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS,
      "Failed to query supported program formats");
}

std::expected<qdmi::Job, qdmi::Error>
qdmi::Device::create_job(QDMI_Program_Format format, const std::string &prog,
                         const size_t &num_shots) const {

  auto supported_formats = get_supported_program_formats();
  if (!supported_formats) {
    return std::unexpected(supported_formats.error());
  }
  if (std::find(supported_formats->begin(), supported_formats->end(), format) ==
      supported_formats->end()) {
    return std::unexpected(
        Error{QDMI_ERROR_NOTSUPPORTED,
              "Program format not supported by this device"});
  }

  if (num_shots == 0) {
    return std::unexpected(Error{QDMI_ERROR_INVALIDARGUMENT,
                                 "Number of shots must be greater than 0"});
  }

  QDMI_Job job = nullptr;
  if (auto created = callFunc(dispatch->deviceCreateJob, "Failed to create job",
                              device, &job);
      !created) {
    return std::unexpected(created.error());
  }

  // Owned from here on, so an error below still frees the job.
  qdmi::Job wrapped(job, dispatch);

  if (auto set = callFunc(
          dispatch->jobSetParameter, "Failed to set program format", job,
          QDMI_JOB_PARAMETER_PROGRAMFORMAT, sizeof(format), &format);
      !set) {
    return std::unexpected(set.error());
  }

  if (auto set = callFunc(dispatch->jobSetParameter, "Failed to set program",
                          job, QDMI_JOB_PARAMETER_PROGRAM, prog.size(),
                          static_cast<const void *>(prog.data()));
      !set) {
    return std::unexpected(set.error());
  }

  size_t n_shots = num_shots;
  if (auto set =
          callFunc(dispatch->jobSetParameter, "Failed to set number of shots",
                   job, QDMI_JOB_PARAMETER_SHOTSNUM, sizeof(size_t), &n_shots);
      !set) {
    return std::unexpected(set.error());
  }

  return wrapped;
}

std::expected<std::string, qdmi::Error> qdmi::Device::get_length_unit() const {
  return asString(query_property<char>(QDMI_DEVICE_PROPERTY_LENGTHUNIT,
                                       "Failed to query device length unit"));
}

std::expected<double, qdmi::Error>
qdmi::Device::get_length_scale_factor() const {
  double scale_factor = 1.0;
  return callFunc(dispatch->deviceQueryDeviceProperty,
                  "Failed to query length scale factor", device,
                  QDMI_DEVICE_PROPERTY_LENGTHSCALEFACTOR, sizeof(double),
                  &scale_factor, nullptr)
      .transform([scale_factor] { return scale_factor; });
}

std::expected<std::string, qdmi::Error>
qdmi::Device::get_duration_unit() const {
  return asString(query_property<char>(QDMI_DEVICE_PROPERTY_DURATIONUNIT,
                                       "Failed to query device duration unit"));
}

std::expected<double, qdmi::Error>
qdmi::Device::get_duration_scale_factor() const {
  double scale_factor = 1.0;
  return callFunc(dispatch->deviceQueryDeviceProperty,
                  "Failed to query duration scale factor", device,
                  QDMI_DEVICE_PROPERTY_DURATIONSCALEFACTOR, sizeof(double),
                  &scale_factor, nullptr)
      .transform([scale_factor] { return scale_factor; });
}

std::expected<uint64_t, qdmi::Error>
qdmi::Device::get_min_atom_distance() const {
  uint64_t raw_distance{};
  return callFunc(dispatch->deviceQueryDeviceProperty,
                  "Failed to query minimum atom distance", device,
                  QDMI_DEVICE_PROPERTY_MINATOMDISTANCE, sizeof(uint64_t),
                  &raw_distance, nullptr)
      .transform([raw_distance] { return raw_distance; });
}

QDMI_Device_Pulse_Support_Level qdmi::Device::get_pulse_support() const {
  QDMI_Device_Pulse_Support_Level level = QDMI_DEVICE_PULSE_SUPPORT_LEVEL_NONE;

  int ret = dispatch->deviceQueryDeviceProperty(
      device, QDMI_DEVICE_PROPERTY_PULSESUPPORT,
      sizeof(QDMI_Device_Pulse_Support_Level), &level, nullptr);

  return (ret == QDMI_SUCCESS) ? level : QDMI_DEVICE_PULSE_SUPPORT_LEVEL_NONE;
}

bool qdmi::Device::supports_pulse_control() const {
  auto level = get_pulse_support();
  return level != QDMI_DEVICE_PULSE_SUPPORT_LEVEL_NONE;
}

bool qdmi::Device::supports_site_pulse() const {
  auto level = get_pulse_support();
  return (level == QDMI_DEVICE_PULSE_SUPPORT_LEVEL_SITE ||
          level == QDMI_DEVICE_PULSE_SUPPORT_LEVEL_SITEANDCHANNEL);
}

bool qdmi::Device::supports_channel_pulse() const {
  auto level = get_pulse_support();
  return (level == QDMI_DEVICE_PULSE_SUPPORT_LEVEL_CHANNEL ||
          level == QDMI_DEVICE_PULSE_SUPPORT_LEVEL_SITEANDCHANNEL);
}

MQSS_SHIM_NS_END
