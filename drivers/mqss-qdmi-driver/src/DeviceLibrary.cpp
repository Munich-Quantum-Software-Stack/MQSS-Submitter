/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "DeviceLibrary.h"

#include "Loader.h"

#include <expected>
#include <string>
#include <utility>

namespace mqss::qdmi_driver {
namespace {

template <typename Fn>
bool resolve(const LibraryRecord &record, const char *name, Fn &slot,
             std::string &error) {
  void *address = findSymbol(record.handle, record.prefix + "_QDMI_" + name);
  if (address == nullptr) {
    error = loaderError();
    return false;
  }
  // dlsym returns a data pointer; the symbol is a function of type Fn.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  slot = reinterpret_cast<Fn>(address);
  return true;
}

} // namespace

std::expected<void, std::string> resolveFunctions(LibraryRecord &record) {
  DeviceFunctions &fn = record.functions;
  std::string error;
  const bool resolved =
      resolve(record, "device_initialize", fn.initialize, error) &&
      resolve(record, "device_finalize", fn.finalize, error) &&
      resolve(record, "device_session_alloc", fn.sessionAlloc, error) &&
      resolve(record, "device_session_set_parameter", fn.sessionSetParameter,
              error) &&
      resolve(record, "device_session_init", fn.sessionInit, error) &&
      resolve(record, "device_session_free", fn.sessionFree, error) &&
      resolve(record, "device_session_query_device_property",
              fn.queryDeviceProperty, error) &&
      resolve(record, "device_session_query_site_property",
              fn.querySiteProperty, error) &&
      resolve(record, "device_session_query_operation_property",
              fn.queryOperationProperty, error) &&
      resolve(record, "device_session_create_device_job", fn.createDeviceJob,
              error) &&
      resolve(record, "device_job_set_parameter", fn.jobSetParameter, error) &&
      resolve(record, "device_job_query_property", fn.jobQueryProperty,
              error) &&
      resolve(record, "device_job_submit", fn.jobSubmit, error) &&
      resolve(record, "device_job_cancel", fn.jobCancel, error) &&
      resolve(record, "device_job_check", fn.jobCheck, error) &&
      resolve(record, "device_job_wait", fn.jobWait, error) &&
      resolve(record, "device_job_get_results", fn.jobGetResults, error) &&
      resolve(record, "device_job_free", fn.jobFree, error);
  if (!resolved) {
    return std::unexpected(std::move(error));
  }
#if MQSS_QDMI_DRIVER_HAS_REATTACHMENT
  // Optional: QDMI_session_retrieve_job_by_id answers QDMI_ERROR_NOTSUPPORTED
  // when it is missing.
  std::string ignored;
  if (!resolve(record, "device_session_retrieve_device_job_by_id",
               fn.retrieveDeviceJobById, ignored)) {
    fn.retrieveDeviceJobById = nullptr;
  }
#endif
  return {};
}

} // namespace mqss::qdmi_driver
