/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// JobTest: the hooks build of the Driver on one multicore config line, with
// an initialized client session whose DEVICES are [mc, mc-core-0,
// mc-core-1]. Device Job ids in the fixture's events equal the IDs its Jobs
// report, so id() links a client Job to its device Job.

#include "DriverTestSupport.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <optional>
#include <qdmi/client.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace mqss::qdmi_driver::testing {

// How a test releases its Jobs, so pin bookkeeping is checked under every
// teardown order.
enum class Teardown : std::uint8_t {
  HoldersFirst,   // QDMI_job_free: Jobs that hold pins, then their members
  MembersFirst,   // QDMI_job_free: members, then the Jobs that hold pins
  SessionFree,    // QDMI_session_free with every Job outstanding
  DriverShutdown, // QDMI_driver_shutdown with every Job outstanding
};

inline std::string
teardownName(const ::testing::TestParamInfo<Teardown> &info) {
  switch (info.param) {
  case Teardown::HoldersFirst:
    return "HoldersFirst";
  case Teardown::MembersFirst:
    return "MembersFirst";
  case Teardown::SessionFree:
    return "SessionFree";
  case Teardown::DriverShutdown:
    return "DriverShutdown";
  }
  return "Unknown";
}

class JobTest : public ::testing::Test {
protected:
  JobTest() : JobTest(configLine(MQSS_TEST_MULTICORE_PATH, "MC")) {}
  explicit JobTest(const std::string &config)
      : config_(config), driver_(MQSS_TEST_DRIVER_HOOKS_PATH, config_),
        hooks_(driver_.module()) {
    if (driver_.init() != QDMI_SUCCESS) {
      throw std::runtime_error("QDMI_driver_init failed");
    }
    session_.emplace(driver_.api());
    if (session_->init() != QDMI_SUCCESS) {
      throw std::runtime_error("QDMI_session_init failed");
    }
    devices_ = session_->devices();
    if (devices_.empty() || devices_.size() % 3 != 0) {
      throw std::runtime_error("expected mc and two Child Devices per line");
    }
  }

  [[nodiscard]] const ClientApi &api() const { return driver_.api(); }
  [[nodiscard]] QDMI_Device parent() const { return devices_[0]; }
  [[nodiscard]] QDMI_Device child(std::size_t index) const {
    return devices_.at(1 + index);
  }
  // DEVICES[index]; with two config lines, index 3 is the second parent.
  [[nodiscard]] QDMI_Device device(std::size_t index) const {
    return devices_.at(index);
  }

  // Creates a Job; throws if the Driver refuses.
  [[nodiscard]] QDMI_Job create(QDMI_Device device) const {
    QDMI_Job job = nullptr;
    if (api().deviceCreateJob(device, &job) != QDMI_SUCCESS) {
      throw std::runtime_error("QDMI_device_create_job failed");
    }
    return job;
  }
  [[nodiscard]] int setFormat(QDMI_Job job, QDMI_Program_Format format) const {
    return api().jobSetParameter(job, QDMI_JOB_PARAMETER_PROGRAMFORMAT,
                                 sizeof(format), &format);
  }
  // `program` must come from a literal or a string: its data() is never null.
  [[nodiscard]] int setProgram(QDMI_Job job, std::string_view program) const {
    return api().jobSetParameter(job, QDMI_JOB_PARAMETER_PROGRAM,
                                 program.size(), program.data());
  }
  // Sets `members` as PROGRAM; an empty list is a non-null value of size 0.
  [[nodiscard]] int setBatch(QDMI_Job batch,
                             const std::vector<QDMI_Job> &members) const {
    const QDMI_Job none = nullptr;
    return api().jobSetParameter(batch, QDMI_JOB_PARAMETER_PROGRAM,
                                 members.size() * sizeof(QDMI_Job),
                                 members.empty() ? &none : members.data());
  }
  [[nodiscard]] int submit(QDMI_Job job) const { return api().jobSubmit(job); }
  void free(QDMI_Job job) const { api().jobFree(job); }

  // The Job's ID property, or "" if the query fails.
  [[nodiscard]] std::string id(QDMI_Job job) const {
    std::size_t bytes = 0;
    if (api().jobQueryProperty(job, QDMI_JOB_PROPERTY_ID, 0, nullptr, &bytes) !=
            QDMI_SUCCESS ||
        bytes == 0) {
      return {};
    }
    std::string text(bytes, '\0');
    if (api().jobQueryProperty(job, QDMI_JOB_PROPERTY_ID, bytes, text.data(),
                               nullptr) != QDMI_SUCCESS) {
      return {};
    }
    text.resize(bytes - 1);
    return text;
  }
  // The fixture's id of a created Job's device Job.
  [[nodiscard]] int deviceJob(QDMI_Job job) const { return std::stoi(id(job)); }

  // PROGRAM as read back, or the failing status.
  [[nodiscard]] int readProgram(QDMI_Job job, std::string &program) const {
    std::size_t bytes = 0;
    int status = api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAM, 0,
                                        nullptr, &bytes);
    if (status != QDMI_SUCCESS) {
      return status;
    }
    program.assign(bytes, '\0');
    status = api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAM, bytes,
                                    program.data(), nullptr);
    return status;
  }
  // The batch list PROGRAM reads back, or the failing status.
  [[nodiscard]] int readBatch(QDMI_Job job,
                              std::vector<QDMI_Job> &members) const {
    std::size_t bytes = 0;
    int status = api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAM, 0,
                                        nullptr, &bytes);
    if (status != QDMI_SUCCESS) {
      return status;
    }
    members.assign(bytes / sizeof(QDMI_Job), nullptr);
    return api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAM, bytes,
                                  members.data(), nullptr);
  }

  // PROGRAMFORMAT as the device answers it, or the failing status.
  [[nodiscard]] int readFormat(QDMI_Job job,
                               QDMI_Program_Format &format) const {
    return api().jobQueryProperty(job, QDMI_JOB_PROPERTY_PROGRAMFORMAT,
                                  sizeof(format), &format, nullptr);
  }

  // How often the fixture freed device Job `deviceJobId`.
  [[nodiscard]] std::size_t freed(int deviceJobId) const {
    return happened("job_free " + std::to_string(deviceJobId));
  }
  // Whether device Job `first` was freed before device Job `second`.
  [[nodiscard]] bool freedBefore(int first, int second) const {
    return before("job_free " + std::to_string(first),
                  "job_free " + std::to_string(second));
  }
  // Each device Job was freed exactly once and never used after that, no
  // member was freed while a batch device Job holding it existed, and no
  // device Job is left.
  void expectOrderlyFrees(const std::vector<int> &deviceJobs) const {
    const auto log = events();
    for (const int job : deviceJobs) {
      EXPECT_EQ(countOf(log, "job_free " + std::to_string(job)), 1U)
          << "device Job " << job;
    }
    EXPECT_TRUE(eventsStartingWith(log, "member_freed_before_batch").empty());
    EXPECT_TRUE(eventsStartingWith(log, "use_after_free").empty());
    EXPECT_TRUE(eventsStartingWith(log, "job_double_free").empty());
    EXPECT_EQ(mc_.liveJobs(), 0U);
  }

  // Releases Jobs as `how` says. `holders` hold pins, `pinned` are their
  // members, and `others` are neither. With MembersFirst, it also checks
  // that every pinned member's device Job outlives its client Job.
  void tearDown(Teardown how, const std::vector<QDMI_Job> &holders,
                const std::vector<QDMI_Job> &pinned,
                const std::vector<QDMI_Job> &others = {}) {
    switch (how) {
    case Teardown::HoldersFirst:
      for (const QDMI_Job job : holders) {
        free(job);
      }
      for (const QDMI_Job job : pinned) {
        free(job);
      }
      for (const QDMI_Job job : others) {
        free(job);
      }
      return;
    case Teardown::MembersFirst: {
      std::vector<int> deferred;
      for (const QDMI_Job job : pinned) {
        deferred.push_back(deviceJob(job));
        free(job);
      }
      for (const int deviceJobId : deferred) {
        EXPECT_EQ(freed(deviceJobId), 0U)
            << "device Job " << deviceJobId << " freed while pinned";
      }
      for (const QDMI_Job job : others) {
        free(job);
      }
      for (const QDMI_Job job : holders) {
        free(job);
      }
      return;
    }
    case Teardown::SessionFree:
      session_->free();
      return;
    case Teardown::DriverShutdown:
      EXPECT_EQ(driver_.shutdown(), QDMI_SUCCESS);
      return;
    }
  }

  [[nodiscard]] std::vector<std::string> events() const { return mc_.events(); }
  [[nodiscard]] std::size_t happened(const std::string &event) const {
    return countOf(events(), event);
  }
  // Whether `first` is in the event log before `second`.
  [[nodiscard]] bool before(const std::string &first,
                            const std::string &second) const {
    const auto log = events();
    const auto a = std::find(log.begin(), log.end(), first);
    const auto b = std::find(log.begin(), log.end(), second);
    return a != log.end() && b != log.end() && a < b;
  }

  const MulticoreControl mc_;
  const TempConfig config_;
  DriverUnderTest driver_;
  const DriverHooks hooks_;
  std::optional<ClientSession> session_;
  std::vector<QDMI_Device> devices_;
};

} // namespace mqss::qdmi_driver::testing
