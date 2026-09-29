/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include "DeviceLibrary.h"
#include "Jobs.h"
#include "Qdmi.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// A client QDMI_Device: one device session, either a configured device's or
// one of its Child Devices'.
struct QDMI_Device_impl_d {
  mqss::qdmi_driver::LibraryRecord *library = nullptr;
  QDMI_Session session = nullptr; // the client session it belongs to
  QDMI_Device_Session deviceSession = nullptr;
  QDMI_Device parent = nullptr;      // null for a configured device
  std::vector<QDMI_Device> children; // CHILDDEVICES order; never for a child
};

// A client QDMI_Session. It is allocated until session_init succeeds, and
// initialized afterwards.
struct QDMI_Session_impl_d {
  bool initialized = false;
  std::optional<std::string> token;
  // Creation order, which is also the DEVICES order: each configured device
  // immediately followed by its children. A wrapper is added before its
  // device session is allocated, so unwinding never misses one.
  std::vector<std::unique_ptr<QDMI_Device_impl_d>> devices;
  // The live-Job registry: every client Job handed out and not yet freed, by
  // handle.
  std::unordered_map<QDMI_Job, mqss::qdmi_driver::JobRecord *> registry;
  // Every Job record of the session, including those whose client Job was
  // freed while a batch still pins its device Job.
  std::vector<std::unique_ptr<mqss::qdmi_driver::JobRecord>> records;
};

namespace mqss::qdmi_driver {

// QDMI_session_*.
int sessionAlloc(QDMI_Session *session);
int sessionSetParameter(QDMI_Session session, QDMI_Session_Parameter param,
                        std::size_t size, const void *value);
int sessionInit(QDMI_Session session);
int sessionQuerySessionProperty(QDMI_Session session,
                                QDMI_Session_Property prop, std::size_t size,
                                void *value, std::size_t *sizeRet);
// Ignores a pointer that is not a live session of this Driver.
void sessionFree(QDMI_Session session) noexcept;
// driver_shutdown: frees every live session, newest first.
void freeAllSessions() noexcept;
// Frees a session's device sessions in reverse creation order (children
// before their parent) and drops the wrappers.
void freeDeviceSessions(QDMI_Session_impl_d &session) noexcept;

// QDMI_device_query_*. CHILDDEVICES is answered from the Driver's own list of
// child QDMI_Device handles, and is QDMI_ERROR_NOTSUPPORTED on a Device
// without children; every other query is forwarded to the device session.
int deviceQueryDeviceProperty(QDMI_Device device, QDMI_Device_Property prop,
                              std::size_t size, void *value,
                              std::size_t *sizeRet);
int deviceQuerySiteProperty(QDMI_Device device, QDMI_Site site,
                            QDMI_Site_Property prop, std::size_t size,
                            void *value, std::size_t *sizeRet);
int deviceQueryOperationProperty(QDMI_Device device, QDMI_Operation operation,
                                 std::size_t numSites, const QDMI_Site *sites,
                                 std::size_t numParams, const double *params,
                                 QDMI_Operation_Property prop, std::size_t size,
                                 void *value, std::size_t *sizeRet);

// Answers a query from `bytes` bytes the Driver holds, by QDMI's rules: a
// null `value` returns only the size, a `size` that is too small is
// QDMI_ERROR_INVALIDARGUMENT, and `sizeRet` is set when it is not null.
int answerQuery(const void *data, std::size_t bytes, std::size_t size,
                void *value, std::size_t *sizeRet);

} // namespace mqss::qdmi_driver
