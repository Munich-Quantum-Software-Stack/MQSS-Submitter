/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// Shared by the library's end-to-end tests over mqss-qdmi-driver and the
// multicore test device library: loading and resetting the fixture, reading
// its controls and recordings, the QDMI_CONF line that points the Driver at
// it, and a QASM2 request. Test-side only; never part of a fixture module.

#include "MulticoreDeviceControl.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Job.h>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unistd.h>
#include <vector>

namespace mqss::submitter::testing::fixtures {

// QDMI values the tests inject or expect, mirrored so no test source needs a
// QDMI header.
constexpr int kQdmiErrorFatal = -1;
constexpr int kQdmiErrorInvalidArgument = -7;
constexpr int kQdmiErrorPermissionDenied = -8;
constexpr int kQdmiErrorNotSupported = -9;
constexpr int kQdmiProgramFormatBatchJob = 9;

// Keeps the multicore fixture loaded and resets its controls around a test,
// so no injected failure or recorded event leaks between tests. Every call
// but loaded() requires loaded().
class MulticoreFixture {
private:
  template <typename Fn, typename... Args>
  auto call(const char *name, Args... args) const {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) -- dlsym
    const auto function = reinterpret_cast<Fn>(dlsym(handle_, name));
    return function(args...);
  }

public:
  explicit MulticoreFixture(const char *path)
      : handle_(dlopen(path, RTLD_NOW | RTLD_LOCAL)) { // NOLINT
    reset();
  }
  MulticoreFixture(const MulticoreFixture &) = delete;
  MulticoreFixture &operator=(const MulticoreFixture &) = delete;
  MulticoreFixture(MulticoreFixture &&) = delete;
  MulticoreFixture &operator=(MulticoreFixture &&) = delete;
  ~MulticoreFixture() {
    reset();
    if (handle_ != nullptr) {
      dlclose(handle_);
    }
  }

  [[nodiscard]] bool loaded() const { return handle_ != nullptr; }

  void inject(int op, int detail, int target, int nth, int status) const {
    call<void (*)(int, int, int, int, int)>("mqss_test_multicore_device_inject",
                                            op, detail, target, nth, status);
  }
  void setBatchOnly(bool enabled) const {
    call<void (*)(int)>("mqss_test_multicore_device_set_batch_only",
                        enabled ? 1 : 0);
  }
  void setParentBatchOnly(bool enabled) const {
    call<void (*)(int)>("mqss_test_multicore_device_set_parent_batch_only",
                        enabled ? 1 : 0);
  }
  void holdBatches(bool hold) const {
    call<void (*)(int)>("mqss_test_multicore_device_hold_batches",
                        hold ? 1 : 0);
  }
  void failBatches(bool enabled) const {
    call<void (*)(int)>("mqss_test_multicore_device_fail_batches",
                        enabled ? 1 : 0);
  }
  [[nodiscard]] std::size_t liveJobs() const {
    return call<std::size_t (*)()>("mqss_test_multicore_device_live_jobs");
  }
  // The core of device Job `job` (-1 for the parent), -2 if it never existed.
  [[nodiscard]] int jobCore(int job) const {
    return call<int (*)(int)>("mqss_test_multicore_device_job_core", job);
  }
  [[nodiscard]] std::vector<std::string> events() const {
    const auto count =
        call<std::size_t (*)()>("mqss_test_multicore_device_event_count");
    std::vector<std::string> result;
    result.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
      result.emplace_back(call<const char *(*)(std::size_t)>(
          "mqss_test_multicore_device_event", i));
    }
    return result;
  }

private:
  void reset() const {
    if (handle_ != nullptr) {
      call<void (*)()>("mqss_test_multicore_device_reset");
    }
  }
  void *handle_;
};

// $QDMI_CONF pointing at a one-line config for `devicePath`; restores the
// previous value and removes the file afterwards.
class ScopedDriverConfig {
public:
  explicit ScopedDriverConfig(const std::string &devicePath)
      : path_(std::filesystem::temp_directory_path() /
              ("mqss-e2e-" + std::to_string(getpid()) + "-" +
               std::to_string(nextId()) + ".conf")) {
    std::ofstream(path_) << devicePath << " MC\n";
    if (const char *existing = std::getenv("QDMI_CONF"); existing != nullptr) {
      previous_ = existing;
    }
    setenv("QDMI_CONF", path_.c_str(), 1); // NOLINT
  }
  ScopedDriverConfig(const ScopedDriverConfig &) = delete;
  ScopedDriverConfig &operator=(const ScopedDriverConfig &) = delete;
  ScopedDriverConfig(ScopedDriverConfig &&) = delete;
  ScopedDriverConfig &operator=(ScopedDriverConfig &&) = delete;
  ~ScopedDriverConfig() {
    if (previous_) {
      setenv("QDMI_CONF", previous_->c_str(), 1); // NOLINT
    } else {
      unsetenv("QDMI_CONF"); // NOLINT
    }
    std::error_code ignored;
    std::filesystem::remove(path_, ignored);
  }

private:
  static int nextId() {
    static int id = 0;
    return id++;
  }
  std::filesystem::path path_;
  std::optional<std::string> previous_;
};

inline std::vector<std::byte> qasm2() {
  const std::string_view text =
      "OPENQASM 2.0;\ninclude \"qelib1.inc\";\nqreg q[1];\ncreg c[1];\n"
      "measure q -> c;\n";
  std::vector<std::byte> bytes;
  bytes.reserve(text.size());
  for (const char c : text) {
    bytes.push_back(static_cast<std::byte>(c));
  }
  return bytes;
}

inline JobRequest qasm2Request(std::uint64_t shots) {
  return JobRequest{.format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                    .payload = qasm2(),
                    .numShots = shots};
}

inline std::size_t countOf(const std::vector<std::string> &entries,
                           std::string_view entry) {
  return static_cast<std::size_t>(std::ranges::count(entries, entry));
}

} // namespace mqss::submitter::testing::fixtures
