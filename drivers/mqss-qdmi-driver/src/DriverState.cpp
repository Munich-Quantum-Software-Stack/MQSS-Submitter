/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "DriverState.h"

#include "Config.h"
#include "DeviceLibrary.h"
#include "Loader.h"
#include "Qdmi.h"
#include "Session.h"
#include "TestHooks.h"

#include <iostream>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mqss::qdmi_driver {
namespace {

constexpr const char *DiagnosticPrefix = "mqss-qdmi-driver: ";

// One line naming the file and line, never a line's contents, which can hold
// a TOKEN.
void reportConfigError(const ConfigError &error) {
  std::cerr << DiagnosticPrefix << (error.path.empty() ? "config" : error.path);
  if (error.line != 0) {
    std::cerr << ':' << error.line;
  }
  std::cerr << ": " << error.reason << '\n';
}

void reportLibraryError(const std::string &configPath,
                        const ConfiguredDevice &device, std::string_view what) {
  std::cerr << DiagnosticPrefix << configPath << ':' << device.line << ": "
            << device.library << " (prefix " << device.prefix << "): " << what
            << '\n';
}

LibraryRecord *findRecord(const DriverState &state, void *handle,
                          const std::string &prefix) {
  for (const auto &record : state.libraries) {
    if (record->handle == handle && record->prefix == prefix) {
      return record.get();
    }
  }
  return nullptr;
}

// Undoes every library record in reverse order: finalize only the initialized
// ones, and dlclose each opened one exactly once, unless its finalize failed.
// Resets the state. Returns false if any finalize failed.
bool releaseLibraries(DriverState &state) noexcept {
  bool finalizeFailed = false;
  // Reverse order without std::ranges (see the unloading rule in Qdmi.h).
  // NOLINTNEXTLINE(modernize-loop-convert)
  for (auto it = state.libraries.rbegin(); it != state.libraries.rend(); ++it) {
    const LibraryRecord &record = **it;
    if (record.initialized) {
      int status = QDMI_ERROR_FATAL;
      try {
        status = record.functions.finalize();
      } catch (...) { // NOLINT(bugprone-empty-catch) -- counts as failed
      }
      if (status < 0) {
        finalizeFailed = true;
        continue; // never dlclose'd: the device may still be running
      }
    }
    try {
      closeLibrary(record.handle, record.path, record.prefix);
    } catch (...) { // NOLINT(bugprone-empty-catch) -- keep releasing the rest
    }
  }
  state = DriverState{};
  return !finalizeFailed;
}

// Set once a device library's finalize fails. The device may still be running
// its own code and cannot safely be initialized again, so every later
// driver_init fails. releaseDriver keeps the own-module reference at the same
// time, so the mark outlives the caller's dlclose.
bool &unusableMark() {
  static bool unusable = false;
  return unusable;
}

// The one line for a failure the Driver's own code raised, with
// as much location as is known. An exception before the config is read has
// none. Writes only strings that already exist, so it is safe after bad_alloc.
void reportFailure(const std::optional<Config> &config,
                   const ConfiguredDevice *current, std::string_view what) {
  if (config && current != nullptr) {
    reportLibraryError(config->path, *current, what);
    return;
  }
  std::cerr << DiagnosticPrefix;
  if (config) {
    std::cerr << config->path << ": ";
  }
  std::cerr << what << '\n';
}

// Opens, resolves, and initializes every configured device's library, in
// config order. `current` names the line being loaded, for the caller's
// diagnostic. On failure the partly built state is left for the caller to
// release.
int loadLibraries(DriverState &state, Config &config,
                  const ConfiguredDevice *&current) {
  state.libraries.reserve(config.devices.size());
  state.devices.reserve(config.devices.size());
  for (ConfiguredDevice &device : config.devices) {
    current = &device;
    checkpoint("driver_init.library_record");
    // Allocate before dlopen, so no allocation failure can leak a handle.
    auto candidate = std::make_unique<LibraryRecord>();
    candidate->path = device.library;
    candidate->prefix = device.prefix;

    candidate->handle = openLibrary(candidate->path, candidate->prefix);
    if (candidate->handle == nullptr) {
      reportLibraryError(config.path, device, loaderError());
      return QDMI_ERROR_FATAL;
    }
    LibraryRecord *record =
        findRecord(state, candidate->handle, candidate->prefix);
    if (record != nullptr) {
      // A repeated pair reuses its record; drop the extra reference at once.
      closeLibrary(candidate->handle, candidate->path, candidate->prefix);
    } else {
      state.libraries.push_back(std::move(candidate)); // reserved: no throw
      record = state.libraries.back().get();
      if (auto resolved = resolveFunctions(*record); !resolved) {
        reportLibraryError(config.path, device, resolved.error());
        return QDMI_ERROR_FATAL;
      }
      if (record->functions.initialize() < 0) {
        reportLibraryError(config.path, device,
                           record->prefix + "_QDMI_device_initialize failed");
        return QDMI_ERROR_FATAL;
      }
      record->initialized = true;
    }
    current = nullptr; // `device` is moved out next
    state.devices.push_back(ConfiguredDeviceEntry{
        .config = std::move(device), .library = record}); // reserved: no throw
  }
  return QDMI_SUCCESS;
}

} // namespace

DriverState &driverState() {
  static DriverState state;
  return state;
}

int driverInit() {
  if (unusableMark()) {
    std::cerr << DiagnosticPrefix
              << "a device library failed to finalize earlier in this "
                 "process; the Driver cannot be initialized again\n";
    return QDMI_ERROR_FATAL;
  }
  DriverState &state = driverState();
  if (state.initialized) {
    std::cerr << DiagnosticPrefix << "already initialized\n";
    return QDMI_ERROR_BADSTATE;
  }
  // Outside the try, so the diagnostic in the catch can still name the line.
  std::optional<Config> config;
  const ConfiguredDevice *current = nullptr;
  int status = QDMI_ERROR_FATAL;
  try {
    auto loaded = loadConfig(MQSS_QDMI_DRIVER_DEFAULT_CONFIG);
    if (!loaded) {
      reportConfigError(loaded.error());
      return QDMI_ERROR_FATAL;
    }
    config.emplace(std::move(*loaded));
    // Taken before any device library is opened, so a failed finalize can
    // always keep the Driver loaded.
    state.ownModule = acquireOwnModule();
    if (state.ownModule == nullptr) {
      std::cerr << DiagnosticPrefix << config->path
                << ": cannot take a reference to the Driver's own module\n";
      state = DriverState{};
      return QDMI_ERROR_FATAL;
    }
    status = loadLibraries(state, *config, current);
  } catch (const std::bad_alloc &) {
    reportFailure(config, current, "out of memory");
    status = QDMI_ERROR_OUTOFMEM;
  } catch (...) {
    reportFailure(config, current, "unexpected error");
    status = QDMI_ERROR_FATAL;
  }
  if (status != QDMI_SUCCESS) {
    // A failed finalize here still returns the status that started the
    // rollback: a failing cleanup never replaces the original failure.
    releaseDriver(state);
    return status;
  }
  state.initialized = true;
  return QDMI_SUCCESS;
}

int driverShutdown() {
  freeAllSessions();
  return releaseDriver(driverState()) ? QDMI_SUCCESS : QDMI_ERROR_FATAL;
}

bool releaseDriver(DriverState &state) noexcept {
  // releaseLibraries resets the state, so take the reference out first.
  void *ownModule = std::exchange(state.ownModule, nullptr);
  if (!releaseLibraries(state)) {
    unusableMark() = true;
    retainOwnModuleForever(ownModule);
    return false;
  }
  releaseOwnModule(ownModule);
  return true;
}

void clearUnusableMark() { unusableMark() = false; }

} // namespace mqss::qdmi_driver
