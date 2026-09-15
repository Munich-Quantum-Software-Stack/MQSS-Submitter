/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <string>
#include <string_view>
#include <utility>

namespace mqss::submitter {

/// @brief The physical quantity a `ScaledValue` carries: which of
/// the Device's scale factors applies to it -- `Length`
/// (`LENGTHSCALEFACTOR`) or `Duration` (`DURATIONSCALEFACTOR`) directly, or
/// `Speed` (`QDMI_OPERATION_PROPERTY_MEANSHUTTLINGSPEED`'s own composite of
/// both: `LENGTHSCALEFACTOR / DURATIONSCALEFACTOR`).
enum class Dimension { Length, Duration, Speed };

/// @brief A QDMI property reported as a raw, unscaled integer together with
/// its Device's scale factor and unit -- e.g. minimum atom
/// distance. Carries both the raw value and the scaled, unit-tagged physical
/// value simultaneously, so no caller re-derives the physical value from the
/// raw one.
template <Dimension D> class ScaledValue {
public:
  /// @brief Constructs a ScaledValue from its raw reading and the Device's
  /// scale factor/unit for this Dimension.
  /// @param raw The raw, unscaled value as reported by the Driver.
  /// @param scaleFactor The Device's scale factor for this Dimension.
  /// @param unit The Device's unit for this Dimension.
  ScaledValue(double raw, double scaleFactor, std::string unit)
      : raw_(raw), scaleFactor_(scaleFactor), unit_(std::move(unit)) {}

  /// @brief Returns the raw, unscaled value exactly as reported by the
  /// Driver.
  /// @return The raw value.
  [[nodiscard]] double raw() const { return raw_; }

  /// @brief Returns the physical value: `raw() * scaleFactor`.
  /// @return The scaled, physical value.
  [[nodiscard]] double scaled() const { return raw_ * scaleFactor_; }

  /// @brief Returns the unit `scaled()` is expressed in.
  /// @return The unit.
  [[nodiscard]] std::string_view unit() const { return unit_; }

private:
  double raw_;
  double scaleFactor_;
  std::string unit_;
};

} // namespace mqss::submitter
