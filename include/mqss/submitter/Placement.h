/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstdint>
#include <memory>
#include <utility>

namespace mqss::submitter {

class Device;

namespace internal {
class DriverImpl;
struct RawDevice;
struct JobPlacement;
} // namespace internal

/// @brief Where `Device::submitJob` may run a Job. A cheap value type:
/// `On` keeps its Child Device's Driver loaded, so a Placement stays valid
/// after the `Device` it was built from is gone, and across copies and
/// moves. It is checked when `submitJob` runs, not when it is built.
class Placement {
public:
  /// @brief On the Device or its first Child Device: `ChildBatch`, then
  /// `ChildStandalone`, then `Standalone`, until one submits; `Standalone`
  /// alone on a Device without usable Child Devices.
  /// @return The automatic placement, `submitJob`'s default.
  // NOLINTNEXTLINE(readability-identifier-naming) -- the spec's name, read as
  // Placement::Auto().
  [[nodiscard]] static Placement Auto();

  /// @brief On the Device itself only: `Standalone`, exactly as
  /// `submitJob` behaved before placement existed.
  /// @return The self placement.
  // NOLINTNEXTLINE(readability-identifier-naming) -- the spec's name, read as
  // Placement::Self().
  [[nodiscard]] static Placement Self();

  /// @brief On `child`: `ChildBatch`, then `ChildStandalone`. `submitJob`
  /// refuses it with `ErrorCode::InvalidArgument`, without any Driver call,
  /// unless `child` is one of that Device's `children()`.
  /// @param child The Child Device to run on.
  /// @return The placement on `child`.
  // NOLINTNEXTLINE(readability-identifier-naming) -- the spec's name, read as
  // Placement::On(child).
  [[nodiscard]] static Placement On(const Device &child);

private:
  friend struct internal::JobPlacement;

  enum class Kind : std::uint8_t { Auto, Self, On };

  Placement(Kind kind, internal::RawDevice *rawDevice,
            std::shared_ptr<internal::DriverImpl> driver)
      : kind_(kind), rawDevice_(rawDevice), driver_(std::move(driver)) {}

  // NOLINTNEXTLINE(readability-identifier-naming) -- the approved placement
  // representation uses this name.
  Kind kind_;
  // NOLINTNEXTLINE(readability-identifier-naming) -- the approved placement
  // representation uses this name.
  internal::RawDevice *rawDevice_;
  // NOLINTNEXTLINE(readability-identifier-naming) -- the approved placement
  // representation uses this name.
  std::shared_ptr<internal::DriverImpl> driver_;
};

} // namespace mqss::submitter
