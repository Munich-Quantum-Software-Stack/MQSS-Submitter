/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "qdmi_lib.hpp"

#include "../DriverLibraryPath.h"

#include <array>
#include <cstdlib>
#include <dlfcn.h>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

MQSS_SHIM_NS_BEGIN

std::expected<std::unique_ptr<QDMIDriverLibrary>, QdmiLoadError>
QDMIDriverLibrary::open(const std::string &libraryName) {

  // if libraryName is empty, check the env var QDMI_DRIVER_LIB_NAME if it is
  // also not available then use the default library name
  std::string lib_name =
      libraryName.empty()
          ? (getenv("QDMI_DRIVER_LIB_NAME") ? getenv("QDMI_DRIVER_LIB_NAME")
                                            : "qdmi_driver")
          : libraryName;

  // Resolved through the shared resolver so the probe (DriverProbe.cpp) and
  // this loader can never disagree about which file they mean.
  const auto resolved = ::mqss::submitter::resolveDriverLibrary(lib_name);
  if (!resolved) {
    return std::unexpected(
        QdmiLoadError{QDMI_ERROR_LIBNOTFOUND, resolved.error().detail});
  }

  // Constructed here rather than returned by value: QDMIDriverLibrary is
  // immovable on purpose, because every handle borrows &dispatch.
  auto library = std::unique_ptr<QDMIDriverLibrary>(new QDMIDriverLibrary());

  library->qdmi_driver_lib_handle.reset(dlopen(resolved->c_str(), RTLD_LAZY));
  if (!library->qdmi_driver_lib_handle) {
    const char *error = dlerror();
    return std::unexpected(
        QdmiLoadError{QDMI_ERROR_LIBNOTFOUND,
                      "Failed to load QDMI Driver library: " +
                          std::string(error != nullptr ? error : "unknown")});
  }

  auto &dispatch = library->dispatch;

  // Every symbol must resolve; a driver missing one cannot be driven at all.
  const std::array<std::expected<void, QdmiLoadError>, 19> loads{
      library->load_symbol(dispatch.driverInit, "QDMI_driver_init"),
      library->load_symbol(dispatch.driverShutdown, "QDMI_driver_shutdown"),
      library->load_symbol(dispatch.sessionAlloc, "QDMI_session_alloc"),
      library->load_symbol(dispatch.sessionSetParameter,
                           "QDMI_session_set_parameter"),
      library->load_symbol(dispatch.sessionInit, "QDMI_session_init"),
      library->load_symbol(dispatch.sessionQuerySessionProperty,
                           "QDMI_session_query_session_property"),
      library->load_symbol(dispatch.sessionFree, "QDMI_session_free"),
      library->load_symbol(dispatch.deviceQueryDeviceProperty,
                           "QDMI_device_query_device_property"),
      library->load_symbol(dispatch.deviceQuerySiteProperty,
                           "QDMI_device_query_site_property"),
      library->load_symbol(dispatch.deviceQueryOperationProperty,
                           "QDMI_device_query_operation_property"),
      library->load_symbol(dispatch.deviceCreateJob, "QDMI_device_create_job"),
      library->load_symbol(dispatch.jobSetParameter, "QDMI_job_set_parameter"),
      library->load_symbol(dispatch.jobQueryProperty,
                           "QDMI_job_query_property"),
      library->load_symbol(dispatch.jobSubmit, "QDMI_job_submit"),
      library->load_symbol(dispatch.jobCancel, "QDMI_job_cancel"),
      library->load_symbol(dispatch.jobCheck, "QDMI_job_check"),
      library->load_symbol(dispatch.jobWait, "QDMI_job_wait"),
      library->load_symbol(dispatch.jobGetResults, "QDMI_job_get_results"),
      library->load_symbol(dispatch.jobFree, "QDMI_job_free")};

  for (const auto &load : loads) {
    if (!load) {
      return std::unexpected(load.error());
    }
  }

  const int status_code = dispatch.driverInit();
  if (status_code != QDMI_SUCCESS) {
    return std::unexpected(QdmiLoadError{
        status_code, "Failed to initialize QDMI Driver library: " +
                         std::to_string(status_code)});
  }
  library->initialized = true;

  return library;
}

QDMIDriverLibrary::~QDMIDriverLibrary() {
  if (initialized && dispatch.driverShutdown != nullptr) {
    int status_code = dispatch.driverShutdown();
    if (status_code != QDMI_SUCCESS) {
      std::cout << "Failed to shutdown QDMI Driver library: "
                << std::to_string(status_code) << '\n';
    }
  }
}

MQSS_SHIM_NS_END
