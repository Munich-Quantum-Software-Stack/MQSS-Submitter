/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// clang-format alphabetizes this block, but ShimAbi.h's own first include is
// ShimNamespace.h (per-version namespace macros) followed by ShimTraits.h, so
// its global pre-includes -- the standard headers QDMI's C headers reach for
// -- still land before the wrapped include below, making it a guard no-op.
#include "shim/ShimAbi.h"       // per-version constant aliases
#include "shim/ShimNamespace.h" // MQSS_SHIM_NS_*, MQSS_SHIM_QDMI_*
#include "shim/ShimTraits.h"    // kHasRetrieveJobById

#include <dlfcn.h>
#include <expected>
#include <memory>
#include <stdexcept>
#include <string>

MQSS_SHIM_QDMI_BEGIN
#include <qdmi/client.h>
MQSS_SHIM_QDMI_END

MQSS_SHIM_NS_BEGIN

// Function pointers type declarations for the QDMI client functions
using QDMI_driver_init_t = int (*)();
using QDMI_driver_shutdown_t = int (*)();
using QDMI_session_alloc_t = int (*)(QDMI_Session *);
using QDMI_session_set_parameter_t = int (*)(QDMI_Session,
                                             QDMI_Session_Parameter, size_t,
                                             const void *);
using QDMI_session_init_t = int (*)(QDMI_Session);
using QDMI_session_query_session_property_t = int (*)(QDMI_Session,
                                                      QDMI_Session_Property,
                                                      size_t, void *, size_t *);
using QDMI_session_free_t = void (*)(QDMI_Session);
using QDMI_device_query_device_property_t = int (*)(QDMI_Device,
                                                    QDMI_Device_Property,
                                                    size_t, void *, size_t *);
using QDMI_device_query_site_property_t = int (*)(QDMI_Device, QDMI_Site,
                                                  QDMI_Site_Property, size_t,
                                                  void *, size_t *);
using QDMI_device_query_operation_property_t = int (*)(
    QDMI_Device, QDMI_Operation, const size_t, const QDMI_Site *, size_t,
    const double *, QDMI_Operation_Property, size_t, void *, size_t *);
using QDMI_device_create_job_t = int (*)(QDMI_Device, QDMI_Job *);
using QDMI_job_set_parameter_t = int (*)(QDMI_Job, QDMI_Job_Parameter, size_t,
                                         const void *);
using QDMI_job_query_property_t = int (*)(QDMI_Job, QDMI_Job_Property, size_t,
                                          void *, size_t *);
using QDMI_job_submit_t = int (*)(QDMI_Job);
using QDMI_job_cancel_t = int (*)(QDMI_Job);
using QDMI_job_check_t = int (*)(QDMI_Job, QDMI_Job_Status *);
using QDMI_job_wait_t = int (*)(QDMI_Job,
                                size_t); // Updated: added timeout parameter
using QDMI_job_get_results_t = int (*)(QDMI_Job, QDMI_Job_Result, size_t,
                                       void *, size_t *);
using QDMI_job_free_t = void (*)(QDMI_Job);

/// @brief A failure while opening a driver library or resolving its symbols.
///
/// Shaped exactly like qdmi::Error, but declared here because qdmi.hpp
/// includes this header rather than the other way round. Session::create()
/// converts one into the other.
struct QdmiLoadError {
  /// @brief The QDMI status code that best describes the failure.
  int statusCode{};
  /// @brief A human-readable description, for logs.
  std::string detail;
};

/// @brief The QDMI client entry points resolved from one driver library.
///
/// These used to be namespace-scope pointers in a shared library, which meant
/// two sessions in one process silently shared one driver's symbols and the
/// last session destroyed would shut down whichever driver was current. A
/// session owns its dispatch; every handle it hands out borrows a pointer to
/// it and stays valid for as long as the session does.
struct QdmiDispatch {
  QDMI_driver_init_t driverInit{};
  QDMI_driver_shutdown_t driverShutdown{};
  QDMI_session_alloc_t sessionAlloc{};
  QDMI_session_set_parameter_t sessionSetParameter{};
  QDMI_session_init_t sessionInit{};
  QDMI_session_query_session_property_t sessionQuerySessionProperty{};
  QDMI_session_free_t sessionFree{};
  QDMI_device_query_device_property_t deviceQueryDeviceProperty{};
  QDMI_device_query_site_property_t deviceQuerySiteProperty{};
  QDMI_device_query_operation_property_t deviceQueryOperationProperty{};
  QDMI_device_create_job_t deviceCreateJob{};
  QDMI_job_set_parameter_t jobSetParameter{};
  QDMI_job_query_property_t jobQueryProperty{};
  QDMI_job_submit_t jobSubmit{};
  QDMI_job_cancel_t jobCancel{};
  QDMI_job_check_t jobCheck{};
  QDMI_job_wait_t jobWait{};
  QDMI_job_get_results_t jobGetResults{};
  QDMI_job_free_t jobFree{};
};

// Class to manage the QDMI driver library
class QDMIDriverLibrary {
public:
  /// @brief Open a QDMI driver library and bind its entry points.
  /// @param libraryName The driver library to dlopen, or empty to use the
  ///        QDMI_DRIVER_LIB_NAME environment variable as before.
  /// @return The opened library, or an Error naming the library or symbol that
  ///         could not be resolved.
  [[nodiscard]] static std::expected<std::unique_ptr<QDMIDriverLibrary>,
                                     QdmiLoadError>
  open(const std::string &libraryName = "");

  ~QDMIDriverLibrary();

  // The handle is an owning unique_ptr and every Device/Job/Site/Operation
  // borrows &dispatch, so a moved-from library would leave dangling borrows.
  // Session therefore holds this behind a unique_ptr: the pointer moves, the
  // object never does, and the borrows stay valid.
  QDMIDriverLibrary(const QDMIDriverLibrary &) = delete;
  QDMIDriverLibrary &operator=(const QDMIDriverLibrary &) = delete;
  QDMIDriverLibrary(QDMIDriverLibrary &&) = delete;
  QDMIDriverLibrary &operator=(QDMIDriverLibrary &&) = delete;

  /// @brief The entry points resolved from this library.
  /// @return A reference valid for this library's lifetime.
  [[nodiscard]] const QdmiDispatch &getDispatch() const noexcept {
    return dispatch;
  }

private:
  std::unique_ptr<void, int (*)(void *)> qdmi_driver_lib_handle{nullptr,
                                                                &dlclose};
  QdmiDispatch dispatch;
  /// @brief Whether QDMI_driver_init() has been called and succeeded.
  ///
  /// open() can fail after the library is already a live object -- a symbol
  /// that will not resolve, or an init that returns a failure -- and the
  /// destructor then runs. Shutting down a driver that was never initialised
  /// is not something QDMI promises to tolerate, so the destructor asks this
  /// rather than merely whether the shutdown symbol resolved.
  bool initialized{false};

  QDMIDriverLibrary() = default;

  /// @brief Resolve one symbol out of the opened library.
  /// @param func_ptr The dispatch member to bind.
  /// @param symbol_name The symbol to look up.
  /// @return Nothing on success, or an Error naming the symbol that a null
  ///         dlsym could not resolve.
  template <typename T>
  [[nodiscard]] std::expected<void, QdmiLoadError>
  load_symbol(T &func_ptr, const char *symbol_name) {
    func_ptr =
        reinterpret_cast<T>(dlsym(qdmi_driver_lib_handle.get(), symbol_name));
    if (func_ptr == nullptr) {
      const char *error = dlerror();
      return std::unexpected(
          QdmiLoadError{QDMI_ERROR_NOTFOUND,
                        "Failed to load symbol " + std::string(symbol_name) +
                            ": " + (error != nullptr ? error : "unknown")});
    }
    return {};
  }
};

MQSS_SHIM_NS_END
