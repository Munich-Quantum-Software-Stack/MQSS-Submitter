/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "TestHooks.h"

#ifdef MQSS_QDMI_DRIVER_TEST_HOOKS

#include "DriverState.h"

#include <cstddef>
#include <new>
#include <string>
#include <vector>

namespace mqss::qdmi_driver {
namespace {

struct HookState {
  std::string armedName;
  int armedRemaining = 0; // hits left until the armed checkpoint throws
  std::vector<std::string> loaderLog;
};

HookState &hookState() {
  static HookState state;
  return state;
}

// Counts a hit of `name`; true on the armed one.
bool armedHit(const char *name) {
  HookState &state = hookState();
  if (state.armedRemaining == 0 || state.armedName != name) {
    return false;
  }
  return --state.armedRemaining == 0;
}

} // namespace

void checkpoint(const char *name) {
  if (armedHit(name)) {
    throw std::bad_alloc();
  }
}

bool failurePoint(const char *name) { return armedHit(name); }

void recordLoaderEvent(const char *action, const std::string &path,
                       const std::string &prefix) {
  hookState().loaderLog.push_back(std::string(action) + " " + path + " " +
                                  prefix);
}

} // namespace mqss::qdmi_driver

extern "C" {

void mqss_qdmi_driver_test_arm_checkpoint(const char *name, int nth) {
  auto &state = mqss::qdmi_driver::hookState();
  state.armedName = name != nullptr ? name : "";
  state.armedRemaining = nth > 0 ? nth : 0;
}

std::size_t mqss_qdmi_driver_test_loader_log_size() {
  return mqss::qdmi_driver::hookState().loaderLog.size();
}

const char *mqss_qdmi_driver_test_loader_log_entry(std::size_t index) {
  const auto &log = mqss::qdmi_driver::hookState().loaderLog;
  return index < log.size() ? log[index].c_str() : nullptr;
}

void mqss_qdmi_driver_test_reset() {
  auto &state = mqss::qdmi_driver::hookState();
  state.armedName.clear();
  state.armedRemaining = 0;
  state.loaderLog.clear();
  mqss::qdmi_driver::clearUnusableMark();
}

} // extern "C"

#endif // MQSS_QDMI_DRIVER_TEST_HOOKS
