/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include "Config.h"
#include "DeviceLibrary.h"
#include "Session.h"

#include <memory>
#include <vector>

namespace mqss::qdmi_driver {

// One config line, bound to the library record it uses.
struct ConfiguredDeviceEntry {
  ConfiguredDevice config;
  LibraryRecord *library = nullptr;
};

// Everything driver_init builds. Nothing here survives driver_shutdown: the
// next driver_init re-reads the config from scratch.
struct DriverState {
  bool initialized = false;
  // The Driver's reference to its own module, held from before the first
  // device library is opened until releaseDriver.
  void *ownModule = nullptr;
  std::vector<std::unique_ptr<LibraryRecord>> libraries; // load order
  std::vector<ConfiguredDeviceEntry> devices;            // config order
  // Every live client session, in allocation order. driver_shutdown frees
  // them all before it finalizes any library.
  std::vector<std::unique_ptr<QDMI_Session_impl_d>> sessions;
};

DriverState &driverState();

// QDMI_driver_init / QDMI_driver_shutdown. driver_init returns
// QDMI_SUCCESS, QDMI_ERROR_BADSTATE (already initialized),
// QDMI_ERROR_OUTOFMEM, or QDMI_ERROR_FATAL for every other failure.
// driver_shutdown returns QDMI_ERROR_FATAL if any finalize failed.
int driverInit();
int driverShutdown();

// Releases the library records (releaseLibraries), then the own-module
// reference. If a finalize failed, marks the Driver unusable, keeps the
// reference for the rest of the process, and returns false.
bool releaseDriver(DriverState &state) noexcept;

// Test hooks only: clears the mark a failed finalize leaves.
void clearUnusableMark();

} // namespace mqss::qdmi_driver
