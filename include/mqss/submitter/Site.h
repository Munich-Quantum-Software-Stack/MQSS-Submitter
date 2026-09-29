/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstdint>
#include <memory>
#include <mqss/submitter/ScaledValue.h>
#include <optional>
#include <string>
#include <utility>

namespace mqss::submitter {

class Device;
class Operation;

namespace internal {
class DriverImpl;
struct RawSite;
struct RawDevice;
} // namespace internal

/// @brief A move-only handle to one individually addressable physical
/// location on a Device (`QDMI_Site`). Every metric is independently
/// optional: an absent metric is a normal outcome, never an `Error`.
class Site {
public:
  Site(const Site &) = delete;
  Site &operator=(const Site &) = delete;
  Site(Site &&) noexcept = default;
  Site &operator=(Site &&) noexcept = default;
  ~Site() = default;

  /// @brief Returns the Site's unique index (`QDMI_SITE_PROPERTY_INDEX`),
  /// used to address it in a Payload. QDMI requires every Site to report
  /// one.
  /// @return The Site's index, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<std::uint64_t> index() const;

  /// @brief Returns the Site's name (`QDMI_SITE_PROPERTY_NAME`).
  /// @return The Site's name, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<std::string> name() const;

  /// @brief Returns the Site's T1 relaxation time
  /// (`QDMI_SITE_PROPERTY_T1`), scaled to a physical duration via the
  /// Device's own scale factor and unit; see `ScaledValue`.
  /// @return The T1 time, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<ScaledValue<Dimension::Duration>> t1() const;

  /// @brief Returns the Site's T2 dephasing time
  /// (`QDMI_SITE_PROPERTY_T2`), scaled to a physical duration via the
  /// Device's own scale factor and unit; see `ScaledValue`.
  /// @return The T2 time, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<ScaledValue<Dimension::Duration>> t2() const;

  /// @brief Returns the Site's X-coordinate
  /// (`QDMI_SITE_PROPERTY_XCOORDINATE`), scaled to a physical length via
  /// the Device's own scale factor and unit; see `ScaledValue`.
  /// @return The X-coordinate, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<ScaledValue<Dimension::Length>>
  xCoordinate() const;

  /// @brief Returns the Site's Y-coordinate
  /// (`QDMI_SITE_PROPERTY_YCOORDINATE`), scaled to a physical length via
  /// the Device's own scale factor and unit; see `ScaledValue`.
  /// @return The Y-coordinate, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<ScaledValue<Dimension::Length>>
  yCoordinate() const;

  /// @brief Returns the Site's Z-coordinate
  /// (`QDMI_SITE_PROPERTY_ZCOORDINATE`), scaled to a physical length via
  /// the Device's own scale factor and unit; see `ScaledValue`.
  /// @return The Z-coordinate, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<ScaledValue<Dimension::Length>>
  zCoordinate() const;

  /// @brief Returns whether the Site is a zone rather than a regular,
  /// point-like Site (`QDMI_SITE_PROPERTY_ISZONE`).
  /// @return Whether the Site is a zone, or `std::nullopt` if it could not
  /// be read.
  [[nodiscard]] std::optional<bool> isZone() const;

  /// @brief Returns the zone's extent along the X-axis
  /// (`QDMI_SITE_PROPERTY_XEXTENT`), scaled to a physical length via the
  /// Device's own scale factor and unit; see `ScaledValue`.
  /// @return The X-extent, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<ScaledValue<Dimension::Length>> xExtent() const;

  /// @brief Returns the zone's extent along the Y-axis
  /// (`QDMI_SITE_PROPERTY_YEXTENT`), scaled to a physical length via the
  /// Device's own scale factor and unit; see `ScaledValue`.
  /// @return The Y-extent, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<ScaledValue<Dimension::Length>> yExtent() const;

  /// @brief Returns the zone's extent along the Z-axis
  /// (`QDMI_SITE_PROPERTY_ZEXTENT`), scaled to a physical length via the
  /// Device's own scale factor and unit; see `ScaledValue`.
  /// @return The Z-extent, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<ScaledValue<Dimension::Length>> zExtent() const;

  /// @brief Returns the index of the module the Site belongs to
  /// (`QDMI_SITE_PROPERTY_MODULEINDEX`).
  /// @return The module index, or `std::nullopt` if it could not be read.
  [[nodiscard]] std::optional<std::uint64_t> moduleIndex() const;

  /// @brief Returns the index of the submodule the Site belongs to within
  /// its module (`QDMI_SITE_PROPERTY_SUBMODULEINDEX`).
  /// @return The submodule index, or `std::nullopt` if it could not be
  /// read.
  [[nodiscard]] std::optional<std::uint64_t> submoduleIndex() const;

private:
  friend class Device;
  friend class Operation;

  /// @brief Constructs a Site handle sharing ownership of its owning
  /// Device's Driver control block.
  /// @param rawSite The opaque `QDMI_Site` handle this Site wraps.
  /// @param rawDevice The opaque `QDMI_Device` handle owning this Site.
  /// @param driver The owning Driver's shared control block.
  Site(internal::RawSite *rawSite, internal::RawDevice *rawDevice,
       std::shared_ptr<internal::DriverImpl> driver)
      : rawSite_(rawSite), rawDevice_(rawDevice), driver_(std::move(driver)) {}

  internal::RawSite *rawSite_;
  internal::RawDevice *rawDevice_;
  std::shared_ptr<internal::DriverImpl> driver_;
};

} // namespace mqss::submitter
