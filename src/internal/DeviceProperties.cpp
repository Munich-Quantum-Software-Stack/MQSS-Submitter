/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <cstddef>
#include <expected>
#include <format>
#include <internal/DeviceProperties.h>
#include <internal/DriverImpl.h>
#include <mqss/submitter/Error.h>
#include <optional>
#include <string>
#include <string_view>

namespace mqss::submitter::internal {

namespace {
// QDMI_STATUS's error enumerators, stable across every supported Spec
// Version -- mirrored here, not included from any vendored QDMI header.
// Verified against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int QdmiErrorFatal = -1;
constexpr int QdmiErrorOutOfMem = -2;
constexpr int QdmiErrorNotImplemented = -3;
constexpr int QdmiErrorLibNotFound = -4;
constexpr int QdmiErrorNotFound = -5;
constexpr int QdmiErrorOutOfRange = -6;
constexpr int QdmiErrorInvalidArgument = -7;
constexpr int QdmiErrorPermissionDenied = -8;
constexpr int QdmiErrorNotSupported = -9;
constexpr int QdmiErrorBadState = -10;
constexpr int QdmiErrorTimeout = -11;
} // namespace

PropertyInvoke devicePropertyInvoke(void *rawDevice, const DriverImpl &driver,
                                    int property) {
  return [&driver, rawDevice, property](std::size_t size, void *value,
                                        std::size_t *sizeRet) {
    return driver.deviceQueryDeviceProperty()(rawDevice, property, size, value,
                                              sizeRet);
  };
}

ErrorCode errorCodeForQdmiStatus(int status) {
  switch (status) {
  case QdmiErrorFatal:
    return ErrorCode::Fatal;
  case QdmiErrorOutOfMem:
    return ErrorCode::OutOfMem;
  case QdmiErrorNotImplemented:
    return ErrorCode::NotImplemented;
  case QdmiErrorLibNotFound:
    return ErrorCode::LibNotFound;
  case QdmiErrorNotFound:
    return ErrorCode::NotFound;
  case QdmiErrorOutOfRange:
    return ErrorCode::OutOfRange;
  case QdmiErrorInvalidArgument:
    return ErrorCode::InvalidArgument;
  case QdmiErrorPermissionDenied:
    return ErrorCode::PermissionDenied;
  case QdmiErrorNotSupported:
    return ErrorCode::NotSupported;
  case QdmiErrorBadState:
    return ErrorCode::BadState;
  case QdmiErrorTimeout:
    return ErrorCode::Timeout;
  default:
    return ErrorCode::Fatal;
  }
}

Error errorForListRead(const ListReadError &error, std::string_view what) {
  if (error.malformed) {
    return Error{ErrorCode::Fatal,
                 std::format("{}: the Driver's answer is malformed", what)};
  }
  return Error{errorCodeForQdmiStatus(error.status), std::string(what)};
}

std::expected<std::string, Error>
queryStringProperty(const PropertyInvoke &invoke, std::string_view what) {
  std::size_t byteSize = 0;
  int status = invoke(0, nullptr, &byteSize);
  if (status < 0) {
    return std::unexpected(
        Error{errorCodeForQdmiStatus(status), std::string(what)});
  }
  std::string result(byteSize > 0 ? byteSize - 1 : 0, '\0');
  if (byteSize > 0) {
    status = invoke(byteSize, result.data(), nullptr);
    if (status < 0) {
      return std::unexpected(
          Error{errorCodeForQdmiStatus(status), std::string(what)});
    }
  }
  return result;
}

std::optional<std::string>
queryOptionalStringProperty(const PropertyInvoke &invoke) {
  std::size_t byteSize = 0;
  if (invoke(0, nullptr, &byteSize) < 0) {
    return std::nullopt;
  }
  std::string result(byteSize > 0 ? byteSize - 1 : 0, '\0');
  if (byteSize > 0 && invoke(byteSize, result.data(), nullptr) < 0) {
    return std::nullopt;
  }
  return result;
}

std::expected<double, Error> queryScaleFactor(const PropertyInvoke &invoke,
                                              std::string_view what) {
  auto result = queryTrivialProperty<double>(invoke, what);
  if (!result && result.error().code() == ErrorCode::NotSupported) {
    // Per the QDMI Spec's own documented default for this property.
    return 1.0;
  }
  return result;
}

} // namespace mqss::submitter::internal
