/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file qdmi_status.cpp
/// @brief The QDMI status-code to name table. It lives in one place so that a
///        status is named identically wherever it surfaces, and so that naming
///        a code cannot itself fail -- the throwing switch this replaced had a
///        separate throw per enumerator.

#include "qdmi.hpp"

#include <string_view>

MQSS_SHIM_NS_BEGIN

std::string_view qdmi::qdmiStatusName(int statusCode) noexcept {
  switch (statusCode) {
  case QDMI_SUCCESS:
    return "QDMI_SUCCESS";
  case QDMI_WARN_GENERAL:
    return "QDMI_WARN_GENERAL";
  case QDMI_ERROR_FATAL:
    return "QDMI_ERROR_FATAL";
  case QDMI_ERROR_OUTOFMEM:
    return "QDMI_ERROR_OUTOFMEM";
  case QDMI_ERROR_NOTIMPLEMENTED:
    return "QDMI_ERROR_NOTIMPLEMENTED";
  case QDMI_ERROR_LIBNOTFOUND:
    return "QDMI_ERROR_LIBNOTFOUND";
  case QDMI_ERROR_NOTFOUND:
    return "QDMI_ERROR_NOTFOUND";
  case QDMI_ERROR_OUTOFRANGE:
    return "QDMI_ERROR_OUTOFRANGE";
  case QDMI_ERROR_INVALIDARGUMENT:
    return "QDMI_ERROR_INVALIDARGUMENT";
  case QDMI_ERROR_PERMISSIONDENIED:
    return "QDMI_ERROR_PERMISSIONDENIED";
  case QDMI_ERROR_NOTSUPPORTED:
    return "QDMI_ERROR_NOTSUPPORTED";
  case QDMI_ERROR_BADSTATE:
    return "QDMI_ERROR_BADSTATE";
  default:
    // A driver built against a newer QDMI may return a code this build does
    // not know; naming it "unknown" is better than pretending it succeeded.
    return "QDMI_ERROR_UNKNOWN";
  }
}

MQSS_SHIM_NS_END
