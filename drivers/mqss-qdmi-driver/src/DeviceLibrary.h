/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include "Qdmi.h"

#include <expected>
#include <string>

namespace mqss::qdmi_driver {

// The <prefix>_QDMI_device_* functions of one device library. Every member is
// required, except retrieveDeviceJobById (1.3.3 builds only).
struct DeviceFunctions {
  decltype(&QDMI_device_initialize) initialize = nullptr;
  decltype(&QDMI_device_finalize) finalize = nullptr;
  decltype(&QDMI_device_session_alloc) sessionAlloc = nullptr;
  decltype(&QDMI_device_session_set_parameter) sessionSetParameter = nullptr;
  decltype(&QDMI_device_session_init) sessionInit = nullptr;
  decltype(&QDMI_device_session_free) sessionFree = nullptr;
  decltype(&QDMI_device_session_query_device_property) queryDeviceProperty =
      nullptr;
  decltype(&QDMI_device_session_query_site_property) querySiteProperty =
      nullptr;
  decltype(&QDMI_device_session_query_operation_property)
      queryOperationProperty = nullptr;
  decltype(&QDMI_device_session_create_device_job) createDeviceJob = nullptr;
#if MQSS_QDMI_DRIVER_HAS_REATTACHMENT
  // nullptr when the device library does not export it.
  decltype(&QDMI_device_session_retrieve_device_job_by_id)
      retrieveDeviceJobById = nullptr;
#endif
  decltype(&QDMI_device_job_set_parameter) jobSetParameter = nullptr;
  decltype(&QDMI_device_job_query_property) jobQueryProperty = nullptr;
  decltype(&QDMI_device_job_submit) jobSubmit = nullptr;
  decltype(&QDMI_device_job_cancel) jobCancel = nullptr;
  decltype(&QDMI_device_job_check) jobCheck = nullptr;
  decltype(&QDMI_device_job_wait) jobWait = nullptr;
  decltype(&QDMI_device_job_get_results) jobGetResults = nullptr;
  decltype(&QDMI_device_job_free) jobFree = nullptr;
};

// One distinct pair of a loaded library (its dlopen handle) and a prefix.
// Config lines that repeat a pair share its record, so the library is
// initialized once. It moves through three stages: opened (handle set),
// symbols resolved, initialized.
struct LibraryRecord {
  std::string path;
  std::string prefix;
  void *handle = nullptr;
  DeviceFunctions functions;
  bool initialized = false;
};

// Resolves every <prefix>_QDMI_device_* symbol; the error is the loader's
// text for the first one missing.
std::expected<void, std::string> resolveFunctions(LibraryRecord &record);

} // namespace mqss::qdmi_driver
