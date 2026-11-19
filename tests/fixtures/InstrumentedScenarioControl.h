/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// Test-side helpers for InstrumentedScenario.h. Never included by the fixture
// itself, so inline functions are fine here.

#include "InstrumentedScenario.h"

#include <algorithm>
#include <cstddef>
#include <dlfcn.h>
#include <generated/FixturePaths.h>
#include <initializer_list>
#include <optional>
#include <string_view>

namespace mqss::submitter::testing::fixtures {

inline void setText(std::array<char, kInstrumentedTextSize> &field,
                    std::string_view text) {
  field.fill('\0');
  std::copy_n(text.begin(), std::min(text.size(), field.size() - 1),
              field.begin());
}

/// A scenario whose DEVICES lists pool Devices 0..n-1, named `names`.
inline InstrumentedScenario
scenarioWithDevices(std::string_view libraryVersion,
                    std::initializer_list<std::string_view> names) {
  InstrumentedScenario scenario;
  setText(scenario.libraryVersion, libraryVersion);
  scenario.deviceCount = names.size();
  std::size_t index = 0;
  for (const std::string_view name : names) {
    scenario.devices.at(index) = static_cast<int>(index);
    setText(scenario.names.at(index), name);
    ++index;
  }
  return scenario;
}

/// Makes pool Device `device` answer CHILDDEVICES successfully with
/// `entries` (pool indices, kChildNull or kChildForeign).
inline void setChildren(InstrumentedScenario &scenario, std::size_t device,
                        std::initializer_list<int> entries) {
  auto &list = scenario.children.at(device);
  list.firstCallStatus = 0;
  list.secondCallStatus = 0;
  list.count = entries.size();
  std::copy(entries.begin(), entries.end(), list.entries.begin());
}

/// The InstrumentedDriver's live counters, through `handle`, a dlopen handle
/// the caller already holds; null if the symbol is missing. The pointer is
/// valid only while the library stays mapped.
[[nodiscard]] inline const InstrumentedCounters *
liveInstrumentedCounters(void *handle) {
  using CountersFn = const InstrumentedCounters *(*)();
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto getCounters = reinterpret_cast<CountersFn>(
      dlsym(handle, "mqss_test_instrumented_driver_counters"));
  return getCounters != nullptr ? getCounters() : nullptr;
}

/// A copy of the InstrumentedDriver's counters, if something else already
/// keeps the library mapped; std::nullopt otherwise. Opens with RTLD_NOLOAD
/// and closes again, so it never loads, unloads or resets the library itself.
[[nodiscard]] inline std::optional<InstrumentedCounters>
mappedInstrumentedCounters() {
  void *handle =
      dlopen(kInstrumentedDriverPath, RTLD_NOW | RTLD_NOLOAD); // NOLINT
  if (handle == nullptr) {
    return std::nullopt;
  }
  std::optional<InstrumentedCounters> result;
  if (const InstrumentedCounters *live = liveInstrumentedCounters(handle)) {
    result = *live;
  }
  dlclose(handle);
  return result;
}

/// Installs a scenario in the InstrumentedDriver at `driverPath` for the
/// lifetime of this object, holding its own dlopen reference so the
/// scenario survives the library loading and unloading it. Construct it
/// before loading the Driver and let it outlive every handle.
class ScopedInstrumentedScenario {
public:
  explicit ScopedInstrumentedScenario(
      const InstrumentedScenario &scenario,
      const char *driverPath = kInstrumentedDriverPath)
      : handle_(dlopen(driverPath, RTLD_NOW | RTLD_LOCAL)) { // NOLINT
    if (handle_ != nullptr) {
      setScenario(&scenario);
    }
  }
  ScopedInstrumentedScenario(const ScopedInstrumentedScenario &) = delete;
  ScopedInstrumentedScenario &
  operator=(const ScopedInstrumentedScenario &) = delete;
  ScopedInstrumentedScenario(ScopedInstrumentedScenario &&) = delete;
  ScopedInstrumentedScenario &operator=(ScopedInstrumentedScenario &&) = delete;
  ~ScopedInstrumentedScenario() {
    if (handle_ != nullptr) {
      setScenario(nullptr);
      dlclose(handle_);
    }
  }

  [[nodiscard]] bool loaded() const { return handle_ != nullptr; }

  [[nodiscard]] InstrumentedCounters counters() const {
    return *liveInstrumentedCounters(handle_);
  }

private:
  void setScenario(const InstrumentedScenario *scenario) const {
    using SetScenarioFn = void (*)(const InstrumentedScenario *);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto set = reinterpret_cast<SetScenarioFn>(
        dlsym(handle_, "mqss_test_instrumented_driver_set_scenario"));
    set(scenario);
  }

  void *handle_;
};

} // namespace mqss::submitter::testing::fixtures
