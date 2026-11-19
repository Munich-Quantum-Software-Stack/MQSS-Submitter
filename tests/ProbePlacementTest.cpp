/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The probe over mqss-qdmi-driver and a multicore Parent Device that, like
// PlanQC's, takes only batch Jobs: the literal submit is blocked by the
// library, and submitJob(Auto) runs as ChildBatch. Built only when
// MQSS_SUBMITTER_BUILD_DRIVER is on.

#include "fixtures/MulticoreEndToEnd.h"
#include "probe/Probe.h"
#include "probe/ProbeOptions.h"
#include "probe/Report.h"

#include <chrono>
#include <gtest/gtest.h>
#include <optional>
#include <string_view>

namespace {

using namespace std::chrono_literals;
using mqss::submitter::probe::probeDriver;
using mqss::submitter::probe::ProbeOptions;
using mqss::submitter::probe::Report;
using mqss::submitter::probe::Row;
using mqss::submitter::probe::Verdict;
using mqss::submitter::testing::fixtures::MulticoreFixture;
using mqss::submitter::testing::fixtures::ScopedDriverConfig;

std::optional<Row> findRow(const Report &report, std::string_view call) {
  for (const auto &section : report.sections) {
    for (const auto &row : section.rows) {
      if (row.call == call) {
        return row;
      }
    }
  }
  return std::nullopt;
}

TEST(ProbePlacement, ABatchOnlyParentRunsAutoAsChildBatch) {
  const MulticoreFixture fixture{MQSS_TEST_E2E_MULTICORE_PATH};
  ASSERT_TRUE(fixture.loaded());
  const ScopedDriverConfig config{MQSS_TEST_E2E_MULTICORE_PATH};
  fixture.setParentBatchOnly(true);

  const Report report =
      probeDriver(ProbeOptions{.driverPath = MQSS_TEST_E2E_DRIVER_PATH,
                               .deviceName = "mc",
                               .timeout = 5s,
                               .shotCount = 4});

  const auto submit = findRow(report, "Job::submit()");
  ASSERT_TRUE(submit.has_value());
  EXPECT_EQ(submit->verdict, Verdict::Skipped);
  EXPECT_EQ(submit->detail, "blocked by the library: Payload not set");
  const auto placed = findRow(report, "Device::submitJob(Auto)");
  ASSERT_TRUE(placed.has_value());
  EXPECT_EQ(placed->verdict, Verdict::Supported) << placed->detail;
  EXPECT_EQ(placed->detail, "ran as ChildBatch");
  const auto waited = findRow(report, "[auto] Job::wait()");
  ASSERT_TRUE(waited.has_value());
  EXPECT_EQ(waited->verdict, Verdict::Supported) << waited->detail;
  EXPECT_EQ(waited->detail, "Done");
  EXPECT_FALSE(findRow(report, "[auto] Job::cancel()").has_value());
  const auto batchJobs =
      findRow(report, "Device::supports(Capability::BatchJobs)");
  ASSERT_TRUE(batchJobs.has_value());
  EXPECT_EQ(batchJobs->detail, "Device accepts the batch format");
}

} // namespace
