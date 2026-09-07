/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "qdmi.hpp"

#include <cstddef>
#include <expected>
#include <functional>
#include <string>
#include <utility>
#include <vector>

MQSS_SHIM_QDMI_BEGIN
#include <qdmi/types.h>
MQSS_SHIM_QDMI_END

MQSS_SHIM_NS_BEGIN

// ============================================================================
// Basic Operation Properties
// ============================================================================

namespace {
/// @brief The first element of a queried property, or a default when the
///        device reported none. Propagates a real query failure unchanged.
/// @param queried The query result to unwrap.
/// @param fallback The value to use when the query returned no elements.
/// @return The first element, the fallback, or the query's error.
template <typename T, typename U>
std::expected<U, qdmi::Error>
firstOr(const std::expected<std::vector<T>, qdmi::Error> &queried, U fallback) {
  if (!queried) {
    return std::unexpected(queried.error());
  }
  return queried->empty() ? fallback : static_cast<U>(queried->front());
}
} // namespace

std::expected<std::string, qdmi::Error> qdmi::Operation::get_name() const {
  size_t size_ret{};
  if (auto sized = callFunc(dispatch->deviceQueryOperationProperty,
                            "Failed to query operation name", device, operation,
                            std::size_t{0}, nullptr, std::size_t{0}, nullptr,
                            QDMI_OPERATION_PROPERTY_NAME, std::size_t{0},
                            nullptr, &size_ret);
      !sized) {
    return std::unexpected(sized.error());
  }
  std::vector<char> value(size_ret);
  if (auto queried = callFunc(
          dispatch->deviceQueryOperationProperty,
          "Failed to query operation name", device, operation, std::size_t{0},
          nullptr, std::size_t{0}, nullptr, QDMI_OPERATION_PROPERTY_NAME,
          size_ret, value.data(), nullptr);
      !queried) {
    return std::unexpected(queried.error());
  }
  return std::string(value.data());
}

std::expected<size_t, qdmi::Error> qdmi::Operation::get_num_qubits() const {
  size_t num_qubits{};
  return callFunc(dispatch->deviceQueryOperationProperty,
                  "Failed to query operation number of qubits", device,
                  operation, std::size_t{0}, nullptr, std::size_t{0}, nullptr,
                  QDMI_OPERATION_PROPERTY_QUBITSNUM, sizeof(size_t),
                  &num_qubits, nullptr)
      .transform([&num_qubits] { return num_qubits; });
}

std::expected<size_t, qdmi::Error> qdmi::Operation::get_num_parameters() const {
  size_t num_params{};
  return callFunc(dispatch->deviceQueryOperationProperty,
                  "Failed to query operation number of parameters", device,
                  operation, std::size_t{0}, nullptr, std::size_t{0}, nullptr,
                  QDMI_OPERATION_PROPERTY_PARAMETERSNUM, sizeof(size_t),
                  &num_params, nullptr)
      .transform([&num_params] { return num_params; });
}

// ============================================================================
// Query Helper Template
// ============================================================================

template <typename T>
std::expected<std::vector<T>, qdmi::Error>
qdmi::Operation::query_operation_property(
    QDMI_Operation_Property property,
    const std::vector<std::reference_wrapper<Site>> &sites,
    const std::vector<double> &parameters) const {

  std::vector<QDMI_Site> sites_v;
  sites_v.reserve(sites.size());
  for (const auto &site : sites) {
    if (site.get().site != nullptr) {
      sites_v.push_back(site.get().site);
    }
  }

  size_t size_ret{};
  if (auto sized = callFunc(
          dispatch->deviceQueryOperationProperty,
          "Failed to query operation property size", device, operation,
          sites_v.size(), sites_v.empty() ? nullptr : sites_v.data(),
          parameters.size(), parameters.empty() ? nullptr : parameters.data(),
          property, std::size_t{0}, nullptr, &size_ret);
      !sized) {
    return std::unexpected(sized.error());
  }

  std::vector<T> value(size_ret / sizeof(T));
  if (!value.empty()) {
    if (auto queried = callFunc(
            dispatch->deviceQueryOperationProperty,
            "Failed to query operation property", device, operation,
            sites_v.size(), sites_v.empty() ? nullptr : sites_v.data(),
            parameters.size(), parameters.empty() ? nullptr : parameters.data(),
            property, size_ret, static_cast<void *>(value.data()), nullptr);
        !queried) {
      return std::unexpected(queried.error());
    }
  }

  return value;
}

// ============================================================================
// Operation Properties with Sites/Parameters
// ============================================================================

std::expected<double, qdmi::Error> qdmi::Operation::get_duration(
    const std::vector<std::reference_wrapper<Site>> &sites,
    const std::vector<double> &parameters) const {
  return firstOr(query_operation_property<double>(
                     QDMI_OPERATION_PROPERTY_DURATION, sites, parameters),
                 0.0);
}

std::expected<double, qdmi::Error> qdmi::Operation::get_fidelity(
    const std::vector<std::reference_wrapper<Site>> &sites,
    const std::vector<double> &parameters) const {
  return firstOr(query_operation_property<double>(
                     QDMI_OPERATION_PROPERTY_FIDELITY, sites, parameters),
                 0.0);
}

std::expected<double, qdmi::Error> qdmi::Operation::get_mean_shuttling_speed(
    const std::vector<std::reference_wrapper<Site>> &sites,
    const std::vector<double> &parameters) const {
  return firstOr(
      query_operation_property<double>(
          QDMI_OPERATION_PROPERTY_MEANSHUTTLINGSPEED, sites, parameters),
      0.0);
}

std::expected<double, qdmi::Error> qdmi::Operation::get_idling_fidelity(
    const std::vector<std::reference_wrapper<Site>> &sites,
    const std::vector<double> &parameters) const {
  return firstOr(query_operation_property<double>(
                     QDMI_OPERATION_PROPERTY_IDLINGFIDELITY, sites, parameters),
                 0.0);
}

// ============================================================================
// Operation Applicability/Connectivity
// ============================================================================

std::expected<std::vector<std::vector<qdmi::Site>>, qdmi::Error>
qdmi::Operation::get_applicable_sites() const {
  auto raw_sites = query_operation_property<QDMI_Site>(
      QDMI_OPERATION_PROPERTY_SITES, {}, {});
  if (!raw_sites) {
    return std::unexpected(raw_sites.error());
  }
  if (raw_sites->empty()) {
    return std::vector<std::vector<qdmi::Site>>{};
  }

  auto num_qubits = get_num_qubits();
  if (!num_qubits) {
    return std::unexpected(num_qubits.error());
  }
  if (*num_qubits == 0) {
    return std::vector<std::vector<qdmi::Site>>{};
  }

  std::vector<std::vector<qdmi::Site>> result;
  result.reserve(raw_sites->size() / *num_qubits);

  for (size_t i = 0; i + *num_qubits <= raw_sites->size(); i += *num_qubits) {
    std::vector<qdmi::Site> site_tuple;
    site_tuple.reserve(*num_qubits);
    for (size_t j = 0; j < *num_qubits; ++j) {
      site_tuple.emplace_back(device, (*raw_sites)[i + j], dispatch);
    }
    result.push_back(std::move(site_tuple));
  }

  return result;
}

std::expected<std::vector<std::pair<qdmi::Site, qdmi::Site>>, qdmi::Error>
qdmi::Operation::get_connectivity() const {
  auto num_qubits = get_num_qubits();
  if (!num_qubits) {
    return std::unexpected(num_qubits.error());
  }
  // Only meaningful for 2-qubit operations.
  if (*num_qubits != 2) {
    return std::vector<std::pair<Site, Site>>{};
  }

  auto site_tuples = get_applicable_sites();
  if (!site_tuples) {
    return std::unexpected(site_tuples.error());
  }

  std::vector<std::pair<Site, Site>> result;
  result.reserve(site_tuples->size());
  for (const auto &tuple : *site_tuples) {
    if (tuple.size() == 2) {
      result.emplace_back(tuple[0], tuple[1]);
    }
  }

  return result;
}

std::expected<bool, qdmi::Error>
qdmi::Operation::is_applicable_to(const std::vector<Site> &sites) const {
  auto num_qubits = get_num_qubits();
  if (!num_qubits) {
    return std::unexpected(num_qubits.error());
  }
  if (sites.size() != *num_qubits) {
    return false;
  }

  std::vector<std::reference_wrapper<Site>> site_refs;
  site_refs.reserve(sites.size());
  for (const auto &site : sites) {
    // The query only reads the site handle; the wrapper needs it non-const.
    site_refs.push_back(std::ref(const_cast<Site &>(site)));
  }

  // A failed fidelity query means "not applicable to these sites", which is
  // an answer rather than a device failure -- this is what the swallowed
  // catch(...) expressed before the conversion.
  auto result = query_operation_property<double>(
      QDMI_OPERATION_PROPERTY_FIDELITY, site_refs, {});
  if (!result) {
    return false;
  }
  return !result->empty();
}

// ============================================================================
// Radius Properties (with length scaling)
// ============================================================================

std::expected<double, qdmi::Error> qdmi::Operation::get_interaction_radius(
    const std::vector<std::reference_wrapper<Site>> &sites,
    const std::vector<double> &parameters) const {
  // The length scale factor lives on the Device and is not reachable from an
  // Operation, so it stays 1.0 exactly as it did before this conversion.
  return firstOr(
      query_operation_property<uint64_t>(
          QDMI_OPERATION_PROPERTY_INTERACTIONRADIUS, sites, parameters),
      0.0);
}

std::expected<double, qdmi::Error> qdmi::Operation::get_blocking_radius(
    const std::vector<std::reference_wrapper<Site>> &sites,
    const std::vector<double> &parameters) const {
  return firstOr(query_operation_property<uint64_t>(
                     QDMI_OPERATION_PROPERTY_BLOCKINGRADIUS, sites, parameters),
                 0.0);
}

// ============================================================================
// Operation Scope
// ============================================================================

std::expected<bool, qdmi::Error> qdmi::Operation::is_zoned() const {
  auto result = query_operation_property<uint64_t>(
      QDMI_OPERATION_PROPERTY_ISZONED, {}, {});
  if (!result) {
    return std::unexpected(result.error());
  }
  return !result->empty() && result->front() != 0;
}

std::expected<bool, qdmi::Error> qdmi::Operation::is_local() const {
  return is_zoned().transform([](bool zoned) { return !zoned; });
}

std::expected<std::string, qdmi::Error>
qdmi::Operation::get_scope_type() const {
  return is_zoned().transform([](bool zoned) {
    return zoned ? std::string("zoned") : std::string("local");
  });
}

std::expected<std::vector<qdmi::Site>, qdmi::Error>
qdmi::Operation::get_applicable_zones() const {
  auto zoned = is_zoned();
  if (!zoned) {
    return std::unexpected(zoned.error());
  }
  // Only makes sense for zoned operations.
  if (!*zoned) {
    return std::vector<qdmi::Site>{};
  }

  auto raw_zones = query_operation_property<QDMI_Site>(
      QDMI_OPERATION_PROPERTY_SITES, {}, {});
  if (!raw_zones) {
    return std::unexpected(raw_zones.error());
  }

  std::vector<qdmi::Site> zones;
  zones.reserve(raw_zones->size());
  for (auto raw_zone : *raw_zones) {
    zones.emplace_back(device, raw_zone, dispatch);
  }

  return zones;
}

// ============================================================================
// Explicit Template Instantiations
// ============================================================================

template std::expected<std::vector<QDMI_Site>, qdmi::Error>
qdmi::Operation::query_operation_property<QDMI_Site>(
    QDMI_Operation_Property, const std::vector<std::reference_wrapper<Site>> &,
    const std::vector<double> &) const;

template std::expected<std::vector<double>, qdmi::Error>
qdmi::Operation::query_operation_property<double>(
    QDMI_Operation_Property, const std::vector<std::reference_wrapper<Site>> &,
    const std::vector<double> &) const;

template std::expected<std::vector<uint64_t>, qdmi::Error>
qdmi::Operation::query_operation_property<uint64_t>(
    QDMI_Operation_Property, const std::vector<std::reference_wrapper<Site>> &,
    const std::vector<double> &) const;

MQSS_SHIM_NS_END
