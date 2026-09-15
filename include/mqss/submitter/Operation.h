/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/ScaledValue.h>
#include <mqss/submitter/Site.h>
#include <span>
#include <string>
#include <vector>

namespace mqss::submitter {

class Device;

namespace internal {
class DriverImpl;
struct RawOperation;
struct RawDevice;
} // namespace internal

/// @brief A move-only handle to one instruction in a Device's native
/// instruction set (`QDMI_Operation`). Every accessor takes an optional
/// Site set: the empty set (the default) means a site-agnostic
/// query, a non-empty set scopes the query to those Sites -- the same
/// accessor shape either way, never two parallel methods.
class Operation {
public:
  Operation(const Operation &) = delete;
  Operation &operator=(const Operation &) = delete;
  Operation(Operation &&) noexcept = default;
  Operation &operator=(Operation &&) noexcept = default;
  ~Operation() = default;

  /// @brief Returns the Operation's name (`QDMI_OPERATION_PROPERTY_NAME`).
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The Operation's name, or the `Error` explaining why it could
  /// not be read.
  [[nodiscard]] std::expected<std::string, Error>
  name(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the number of Sites the Operation acts on
  /// (`QDMI_OPERATION_PROPERTY_QUBITSNUM`).
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The Site count, or the `Error` explaining why it could not be
  /// read.
  [[nodiscard]] std::expected<std::uint64_t, Error>
  operandSiteCount(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the number of floating-point parameters the Operation
  /// takes (`QDMI_OPERATION_PROPERTY_PARAMETERSNUM`).
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The parameter count, or the `Error` explaining why it could
  /// not be read.
  [[nodiscard]] std::expected<std::uint64_t, Error>
  parametersNum(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the Operation's duration
  /// (`QDMI_OPERATION_PROPERTY_DURATION`), scaled to a physical duration
  /// via the Device's own scale factor and unit; see `ScaledValue`.
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The duration, or the `Error` explaining why it could not be
  /// read.
  [[nodiscard]] std::expected<ScaledValue<Dimension::Duration>, Error>
  duration(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the Operation's fidelity
  /// (`QDMI_OPERATION_PROPERTY_FIDELITY`).
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The fidelity, or the `Error` explaining why it could not be
  /// read.
  [[nodiscard]] std::expected<double, Error>
  fidelity(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the maximum distance between Sites that can be
  /// involved in the Operation
  /// (`QDMI_OPERATION_PROPERTY_INTERACTIONRADIUS`), scaled to a physical
  /// length via the Device's own scale factor and unit; see `ScaledValue`.
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The interaction radius, or the `Error` explaining why it
  /// could not be read.
  [[nodiscard]] std::expected<ScaledValue<Dimension::Length>, Error>
  interactionRadius(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the minimum distance Sites not involved in the
  /// Operation must keep to avoid crosstalk
  /// (`QDMI_OPERATION_PROPERTY_BLOCKINGRADIUS`), scaled to a physical
  /// length via the Device's own scale factor and unit; see `ScaledValue`.
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The blocking radius, or the `Error` explaining why it could
  /// not be read.
  [[nodiscard]] std::expected<ScaledValue<Dimension::Length>, Error>
  blockingRadius(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the fidelity of Sites idling within the affected area
  /// of a zoned Operation (`QDMI_OPERATION_PROPERTY_IDLINGFIDELITY`).
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The idling fidelity, or the `Error` explaining why it could
  /// not be read.
  [[nodiscard]] std::expected<double, Error>
  idlingFidelity(std::span<const Site> siteSet = {}) const;

  /// @brief Returns whether the Operation is zoned, i.e. applies to every
  /// Site within a zone at once (`QDMI_OPERATION_PROPERTY_ISZONED`).
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return Whether the Operation is zoned, or the `Error` explaining why
  /// it could not be read.
  [[nodiscard]] std::expected<bool, Error>
  isZoned(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the Sites the Operation is applicable to
  /// (`QDMI_OPERATION_PROPERTY_SITES`).
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The applicable Sites, or the `Error` explaining why they
  /// could not be read.
  [[nodiscard]] std::expected<std::vector<Site>, Error>
  sites(std::span<const Site> siteSet = {}) const;

  /// @brief Returns the Operation's mean shuttling speed
  /// (`QDMI_OPERATION_PROPERTY_MEANSHUTTLINGSPEED`): the one
  /// property scaled by a composite of both the Device's length and
  /// duration scale factors (`length_scale_factor / duration_scale_factor`)
  /// rather than either alone.
  /// @param siteSet The Sites to scope the query to, or empty for a
  /// site-agnostic query.
  /// @return The mean shuttling speed, or the `Error` explaining why it
  /// could not be read.
  [[nodiscard]] std::expected<ScaledValue<Dimension::Speed>, Error>
  meanShuttlingSpeed(std::span<const Site> siteSet = {}) const;

private:
  friend class Device;

  /// @brief Constructs an Operation handle sharing ownership of its owning
  /// Device's Driver control block.
  /// @param rawOperation The opaque `QDMI_Operation` handle this Operation
  /// wraps.
  /// @param rawDevice The opaque `QDMI_Device` handle owning this
  /// Operation.
  /// @param driver The owning Driver's shared control block.
  Operation(internal::RawOperation *rawOperation,
            internal::RawDevice *rawDevice,
            std::shared_ptr<internal::DriverImpl> driver)
      : rawOperation_(rawOperation), rawDevice_(rawDevice),
        driver_(std::move(driver)) {}

  /// @brief Resolves `siteSet` to the raw `QDMI_Site` handles underneath
  /// it, the one piece of a `QDMI_device_query_operation_property` call
  /// every accessor above needs but that requires Site's private raw
  /// handle -- kept here as the sole place that reaches into it.
  /// @param siteSet The Sites to scope a query to.
  /// @return The matching raw `QDMI_Site` handles, in the same order.
  [[nodiscard]] std::vector<void *>
  rawSiteHandles(std::span<const Site> siteSet) const;

  internal::RawOperation *rawOperation_;
  internal::RawDevice *rawDevice_;
  std::shared_ptr<internal::DriverImpl> driver_;
};

} // namespace mqss::submitter
