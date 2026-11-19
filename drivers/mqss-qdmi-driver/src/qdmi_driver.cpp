/*
 * Copyright (c) 2024 - 2026 QDMI Maintainers
 * All rights reserved.
 *
 * Licensed under the Apache License v2.0 with LLVM Exceptions (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * https://llvm.org/LICENSE.txt
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
 * License for the specific language governing permissions and limitations under
 * the License.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/** @file
 * @brief The mqss-qdmi-driver's exported entry points.
 * @details Derived from QDMI's examples/driver/qdmi_example_driver.cpp at tag
 * v1.3.3; see ../NOTICE. Each export delegates to the Driver's internals
 * (namespace mqss::qdmi_driver) inside one exception boundary.
 */

#include "DriverState.h"
#include "Jobs.h"
#include "Qdmi.h"
#include "Session.h"

#include <cstddef>
#include <new>
#include <utility>

namespace {

// The one exception boundary: no exception leaves an export.
// std::bad_alloc becomes QDMI_ERROR_OUTOFMEM, anything else QDMI_ERROR_FATAL.
template <typename Body> int guarded(Body &&body) noexcept {
  try {
    return std::forward<Body>(body)();
  } catch (const std::bad_alloc &) {
    return QDMI_ERROR_OUTOFMEM;
  } catch (...) {
    return QDMI_ERROR_FATAL;
  }
}

// The same boundary for the void exports, which cannot report failure.
template <typename Body> void guardedVoid(Body &&body) noexcept {
  try {
    std::forward<Body>(body)();
  } catch (...) { // NOLINT(bugprone-empty-catch) -- nothing to report to
  }
}

} // namespace

// The exports take the parameter names of the QDMI header they define.
// NOLINTBEGIN(readability-identifier-naming)

int QDMI_driver_init() {
  return guarded([] { return mqss::qdmi_driver::driverInit(); });
}

int QDMI_driver_shutdown() {
  return guarded([] { return mqss::qdmi_driver::driverShutdown(); });
}

int QDMI_session_alloc(QDMI_Session *session) {
  return guarded([&] { return mqss::qdmi_driver::sessionAlloc(session); });
}

int QDMI_session_set_parameter(QDMI_Session session,
                               QDMI_Session_Parameter param, size_t size,
                               const void *value) {
  return guarded([&] {
    return mqss::qdmi_driver::sessionSetParameter(session, param, size, value);
  });
}

int QDMI_session_init(QDMI_Session session) {
  return guarded([&] { return mqss::qdmi_driver::sessionInit(session); });
}

int QDMI_session_query_session_property(QDMI_Session session,
                                        QDMI_Session_Property prop, size_t size,
                                        void *value, size_t *size_ret) {
  return guarded([&] {
    return mqss::qdmi_driver::sessionQuerySessionProperty(session, prop, size,
                                                          value, size_ret);
  });
}

void QDMI_session_free(QDMI_Session session) {
  guardedVoid([&] { mqss::qdmi_driver::sessionFree(session); });
}

int QDMI_device_query_device_property(QDMI_Device device,
                                      QDMI_Device_Property prop, size_t size,
                                      void *value, size_t *size_ret) {
  return guarded([&] {
    return mqss::qdmi_driver::deviceQueryDeviceProperty(device, prop, size,
                                                        value, size_ret);
  });
}

int QDMI_device_query_site_property(QDMI_Device device, QDMI_Site site,
                                    QDMI_Site_Property prop, size_t size,
                                    void *value, size_t *size_ret) {
  return guarded([&] {
    return mqss::qdmi_driver::deviceQuerySiteProperty(device, site, prop, size,
                                                      value, size_ret);
  });
}

int QDMI_device_query_operation_property(
    QDMI_Device device, QDMI_Operation operation, size_t num_sites,
    const QDMI_Site *sites, size_t num_params, const double *params,
    QDMI_Operation_Property prop, size_t size, void *value, size_t *size_ret) {
  return guarded([&] {
    return mqss::qdmi_driver::deviceQueryOperationProperty(
        device, operation, num_sites, sites, num_params, params, prop, size,
        value, size_ret);
  });
}

int QDMI_device_create_job(QDMI_Device device, QDMI_Job *job) {
  return guarded(
      [&] { return mqss::qdmi_driver::deviceCreateJob(device, job); });
}

#if MQSS_QDMI_DRIVER_HAS_REATTACHMENT
int QDMI_session_retrieve_job_by_id(QDMI_Device device, const char *job_id,
                                    QDMI_Job *job) {
  return guarded([&] {
    return mqss::qdmi_driver::sessionRetrieveJobById(device, job_id, job);
  });
}
#endif

int QDMI_job_set_parameter(QDMI_Job job, QDMI_Job_Parameter param, size_t size,
                           const void *value) {
  return guarded([&] {
    return mqss::qdmi_driver::jobSetParameter(job, param, size, value);
  });
}

int QDMI_job_query_property(QDMI_Job job, QDMI_Job_Property prop, size_t size,
                            void *value, size_t *size_ret) {
  return guarded([&] {
    return mqss::qdmi_driver::jobQueryProperty(job, prop, size, value,
                                               size_ret);
  });
}

int QDMI_job_submit(QDMI_Job job) {
  return guarded([&] { return mqss::qdmi_driver::jobSubmit(job); });
}

int QDMI_job_cancel(QDMI_Job job) {
  return guarded([&] { return mqss::qdmi_driver::jobCancel(job); });
}

int QDMI_job_check(QDMI_Job job, QDMI_Job_Status *status) {
  return guarded([&] { return mqss::qdmi_driver::jobCheck(job, status); });
}

int QDMI_job_wait(QDMI_Job job, size_t timeout) {
  return guarded([&] { return mqss::qdmi_driver::jobWait(job, timeout); });
}

int QDMI_job_get_results(QDMI_Job job, QDMI_Job_Result result, size_t size,
                         void *data, size_t *size_ret) {
  return guarded([&] {
    return mqss::qdmi_driver::jobGetResults(job, result, size, data, size_ret);
  });
}

void QDMI_job_free(QDMI_Job job) {
  guardedVoid([&] { mqss::qdmi_driver::jobFree(job); });
}

// NOLINTEND(readability-identifier-naming)
