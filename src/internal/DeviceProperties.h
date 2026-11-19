/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/ScaledValue.h>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mqss::submitter::internal {

class DriverImpl;

// QDMI_DEVICE_PROPERTY_T's LENGTHUNIT/LENGTHSCALEFACTOR/DURATIONUNIT/
// DURATIONSCALEFACTOR enumerators -- stable across every supported Spec
// Version -- shared here since Device, Site and Operation property
// accessors alike need a Device's length/duration unit and scale factor to
// build a `ScaledValue`. Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int kDevicePropertyLengthUnit = 10;
constexpr int kDevicePropertyLengthScaleFactor = 11;
constexpr int kDevicePropertyDurationUnit = 12;
constexpr int kDevicePropertyDurationScaleFactor = 13;

// QDMI's custom-slot numbering, identical across every enum family that
// declares CUSTOM1..CUSTOM5 (QDMI_DEVICE_PROPERTY_T, QDMI_SITE_PROPERTY_T,
// QDMI_OPERATION_PROPERTY_T, QDMI_PROGRAM_FORMAT_T, QDMI_JOB_RESULT_T,
// QDMI_JOB_PARAMETER_T, QDMI_JOB_PROPERTY_T, QDMI_SESSION_PARAMETER_T) and
// every supported Spec Version, so every custom-slot accessor shares this one
// value. Verified against each family's own enumerator in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp, so a QDMI version that
// renumbers one family fails the build.
constexpr int kCustomPropertySlot1 = 999999995;

/// @brief Maps a 1-based custom property/parameter index (as exposed on the
/// public API, e.g. `Device::customProperty<T>(int)`) to its raw QDMI
/// `CUSTOM1..CUSTOM5` enumerator value.
/// @param index A 1-based custom slot index (1 maps to `CUSTOM1`).
/// @return The raw QDMI enumerator value for that slot.
[[nodiscard]] constexpr int customPropertyId(int index) {
  return kCustomPropertySlot1 + (index - 1);
}

/// @brief Abstracts the two-call, size-then-value QDMI property query shape
/// (`query_*_property(..., size, value, size_ret)`) behind one callable, so
/// the helpers below serve Device, Site, Operation and Job property queries
/// alike.
using PropertyInvoke =
    std::function<int(std::size_t size, void *value, std::size_t *sizeRet)>;

/// @brief Binds a Device property query for immediate use by the helpers below.
/// The Driver and Device must remain alive until the query completes.
[[nodiscard]] PropertyInvoke
devicePropertyInvoke(void *rawDevice, const DriverImpl &driver, int property);

/// @brief Maps a QDMI status code to this library's stable `ErrorCode`.
/// Only meaningful for negative (error) codes: `QDMI_SUCCESS` (0)
/// and `QDMI_WARN_GENERAL` (1) are both success and must never reach this
/// function as a failure.
/// @param status A negative QDMI status code.
/// @return The matching `ErrorCode`, or `ErrorCode::Fatal` for an
/// unrecognized code.
[[nodiscard]] ErrorCode errorCodeForQdmiStatus(int status);

/// @brief Reads a fixed-size property in a single value call: its size is
/// known from `T`, so it never needs to be queried first.
/// @tparam T The property's wire type (e.g. `double`, `std::uint64_t`).
/// @param invoke Performs one size-then-value QDMI property query call.
/// @param what A short, human-readable description of the property, used
/// only in the `Error` message on failure.
/// @return The property's value, or the `Error` explaining why it could not
/// be read.
template <typename T>
[[nodiscard]] std::expected<T, Error>
queryTrivialProperty(const PropertyInvoke &invoke, std::string_view what) {
  T result{};
  const int status = invoke(sizeof(T), &result, nullptr);
  if (status < 0) {
    return std::unexpected(
        Error{errorCodeForQdmiStatus(status), std::string(what)});
  }
  return result;
}

/// @brief Reads a NUL-terminated string property via the two-call pattern:
/// once to learn its byte size, once to read it.
/// @param invoke Performs one size-then-value QDMI property query call.
/// @param what A short, human-readable description of the property, used
/// only in the `Error` message on failure.
/// @return The property's value (without its trailing NUL), or the `Error`
/// explaining why it could not be read.
[[nodiscard]] std::expected<std::string, Error>
queryStringProperty(const PropertyInvoke &invoke, std::string_view what);

/// @brief Why a checked list read failed: a negative QDMI status from either
/// call, or an answer that is malformed.
struct ListReadError {
  /// @brief True for a malformed answer: a byte size that is not a multiple
  /// of the element size, too large for the destination vector, or different
  /// or unreported on the second call. `status` is meaningless then.
  bool malformed = false;
  /// @brief The negative QDMI status, when `malformed` is false.
  int status = 0;
};

/// @brief Reads a homogeneous list property in two calls, checked: the byte
/// size from the first call must be a multiple of `sizeof(T)` and fit the
/// vector's `max_size()` before anything is allocated; the second call gets
/// a buffer of exactly that size, its status is checked like the first
/// call's, and the size it reports must equal the first one. A status of
/// zero or more counts as success. A size within `max_size()` whose
/// allocation still fails throws `std::bad_alloc`.
/// @tparam T The list element's wire type (e.g. a raw handle, `void*`).
/// @param invoke Performs one size-then-value QDMI property query call.
/// @return The elements, or why they could not be read.
template <typename T>
[[nodiscard]] std::expected<std::vector<T>, ListReadError>
readCheckedList(const PropertyInvoke &invoke) {
  std::size_t byteSize = 0;
  int status = invoke(0, nullptr, &byteSize);
  if (status < 0) {
    return std::unexpected(ListReadError{.malformed = false, .status = status});
  }
  if (byteSize % sizeof(T) != 0) {
    return std::unexpected(ListReadError{.malformed = true});
  }
  const std::size_t count = byteSize / sizeof(T);
  std::vector<T> result;
  if (count > result.max_size()) {
    return std::unexpected(ListReadError{.malformed = true});
  }
  if (count == 0) {
    return result;
  }
  result.resize(count);
  // No valid answer equals this sentinel (count <= max_size() keeps byteSize
  // below it), so a value call that does not report its size is malformed:
  // the size must be reported again, not assumed.
  std::size_t secondByteSize = std::numeric_limits<std::size_t>::max();
  status = invoke(count * sizeof(T), result.data(), &secondByteSize);
  if (status < 0) {
    return std::unexpected(ListReadError{.malformed = false, .status = status});
  }
  if (secondByteSize != byteSize) {
    return std::unexpected(ListReadError{.malformed = true});
  }
  return result;
}

/// @brief Turns a failed checked list read into this library's `Error`: a
/// malformed answer is `ErrorCode::Fatal`, a status maps through
/// `errorCodeForQdmiStatus`.
/// @param error The failed read.
/// @param what A short, human-readable description of the property.
/// @return The matching `Error`.
[[nodiscard]] Error errorForListRead(const ListReadError &error,
                                     std::string_view what);

/// @brief Reads a homogeneous list property with `readCheckedList`,
/// reporting any failure as an `Error` (`errorForListRead`).
/// @tparam T The list element's wire type (e.g. a raw handle, `void*`).
/// @param invoke Performs one size-then-value QDMI property query call.
/// @param what A short, human-readable description of the property, used
/// only in the `Error` message on failure.
/// @return The property's elements, or the `Error` explaining why they
/// could not be read.
template <typename T>
[[nodiscard]] std::expected<std::vector<T>, Error>
queryListProperty(const PropertyInvoke &invoke, std::string_view what) {
  auto list = readCheckedList<T>(invoke);
  if (!list) {
    return std::unexpected(errorForListRead(list.error(), what));
  }
  return std::move(*list);
}

/// @brief Reads a fixed-size property that is normal to be absent:
/// any failure -- including but not limited to `QDMI_ERROR_NOTSUPPORTED` --
/// collapses to `std::nullopt` rather than surfacing as an `Error`, since
/// Site metrics have no `Error` channel to surface one through.
/// @tparam T The property's wire type (e.g. `double`, `std::uint64_t`).
/// @param invoke Performs one size-then-value QDMI property query call.
/// @return The property's value, or `std::nullopt` if it could not be read.
template <typename T>
[[nodiscard]] std::optional<T>
queryOptionalTrivialProperty(const PropertyInvoke &invoke) {
  T result{};
  if (invoke(sizeof(T), &result, nullptr) < 0) {
    return std::nullopt;
  }
  return result;
}

/// @brief Reads a NUL-terminated string property that is normal to be
/// absent: any failure collapses to `std::nullopt`, mirroring
/// `queryOptionalTrivialProperty`.
/// @param invoke Performs one size-then-value QDMI property query call.
/// @return The property's value (without its trailing NUL), or
/// `std::nullopt` if it could not be read.
[[nodiscard]] std::optional<std::string>
queryOptionalStringProperty(const PropertyInvoke &invoke);

/// @brief Reads a Device's length or duration scale factor, defaulting to
/// `1.0` (the QDMI Spec's documented default) when the Device does not
/// report one. Shared by the Device, Site and Operation accessors.
/// @param invoke Performs one size-then-value QDMI property query call for
/// `QDMI_DEVICE_PROPERTY_LENGTHSCALEFACTOR` or `DURATIONSCALEFACTOR`.
/// @param what A short, human-readable description of the property, used
/// only in the `Error` message on failure.
/// @return The scale factor, or the `Error` explaining why it could not be
/// read (other than simply being unsupported).
[[nodiscard]] std::expected<double, Error>
queryScaleFactor(const PropertyInvoke &invoke, std::string_view what);

/// @brief Reads a raw, unscaled property together with its Device's scale
/// factor and unit, composing all three into a `ScaledValue`. Used by every
/// scaled property (T1/T2, coordinates, extents, durations, radii).
/// @tparam D The `ScaledValue`'s `Dimension` (`Length` or `Duration`).
/// @tparam RawT The raw property's wire type (`std::uint64_t` for every
/// scaled property except Site coordinates, which are `std::int64_t`).
/// @param rawInvoke Performs one size-then-value QDMI query call for the
/// raw, unscaled property itself.
/// @param scaleFactorInvoke Performs one size-then-value QDMI query call for
/// the Device's matching scale factor.
/// @param unitInvoke Performs one size-then-value QDMI query call for the
/// Device's matching unit.
/// @param what A short, human-readable description of the property, used
/// only in the `Error` message on failure.
/// @return The `ScaledValue`, or the `Error` explaining why it could not be
/// read.
template <Dimension D, typename RawT = std::uint64_t>
[[nodiscard]] std::expected<ScaledValue<D>, Error>
queryScaledValue(const PropertyInvoke &rawInvoke,
                 const PropertyInvoke &scaleFactorInvoke,
                 const PropertyInvoke &unitInvoke, std::string_view what) {
  const auto raw = queryTrivialProperty<RawT>(rawInvoke, what);
  if (!raw) {
    return std::unexpected(raw.error());
  }
  const auto scaleFactor = queryScaleFactor(scaleFactorInvoke, what);
  if (!scaleFactor) {
    return std::unexpected(scaleFactor.error());
  }
  auto unit = queryStringProperty(unitInvoke, what);
  if (!unit) {
    return std::unexpected(unit.error());
  }
  return ScaledValue<D>{static_cast<double>(*raw), *scaleFactor,
                        std::move(*unit)};
}

/// @brief The optional counterpart to `queryScaledValue`: a failure at any
/// of the three steps collapses to `std::nullopt` rather than an `Error`.
/// @tparam D The `ScaledValue`'s `Dimension` (`Length` or `Duration`).
/// @tparam RawT The raw property's wire type (`std::uint64_t` for every
/// scaled property except Site coordinates, which are `std::int64_t`).
/// @param rawInvoke Performs one size-then-value QDMI query call for the
/// raw, unscaled property itself.
/// @param scaleFactorInvoke Performs one size-then-value QDMI query call for
/// the Device's matching scale factor.
/// @param unitInvoke Performs one size-then-value QDMI query call for the
/// Device's matching unit.
/// @return The `ScaledValue`, or `std::nullopt` if it could not be read.
template <Dimension D, typename RawT = std::uint64_t>
[[nodiscard]] std::optional<ScaledValue<D>>
queryOptionalScaledValue(const PropertyInvoke &rawInvoke,
                         const PropertyInvoke &scaleFactorInvoke,
                         const PropertyInvoke &unitInvoke) {
  const auto raw = queryOptionalTrivialProperty<RawT>(rawInvoke);
  if (!raw) {
    return std::nullopt;
  }
  const auto scaleFactor = queryScaleFactor(scaleFactorInvoke, "scale factor");
  if (!scaleFactor) {
    return std::nullopt;
  }
  const auto unit = queryOptionalStringProperty(unitInvoke);
  if (!unit) {
    return std::nullopt;
  }
  return ScaledValue<D>{static_cast<double>(*raw), *scaleFactor, *unit};
}

} // namespace mqss::submitter::internal
