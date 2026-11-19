/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Runs the probe end to end against the real, vendored QDMI v1.3.3 example
// Driver. The assertions are deliberately structural -- every expected
// section and row is present, and the run completes -- never a golden diff
// of the whole report: fidelity, queue length and shot results all legitimately
// differ from run to run.

#include "fixtures/ScopedQdmiConf.h"

#include <chrono>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <probe/Probe.h>
#include <probe/ProbeOptions.h>
#include <probe/Report.h>
#include <string>

namespace {

using namespace std::chrono_literals;
using mqss::submitter::probe::probeDriver;
using mqss::submitter::probe::ProbeOptions;
using mqss::submitter::probe::renderMarkdown;
using mqss::submitter::probe::Report;
using mqss::submitter::probe::Verdict;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

ProbeOptions exampleDriverOptions() {
  return ProbeOptions{.driverPath = kExampleDriverV133Path,
                      .token = "probe-integration-test",
                      .timeout = 5s,
                      .shotCount = 16};
}

bool hasRow(const Report &report, std::string_view call) {
  for (const auto &section : report.sections) {
    for (const auto &row : section.rows) {
      if (row.call == call) {
        return true;
      }
    }
  }
  return false;
}

TEST(ProbeIntegrationTest, ProbesEveryDeviceTheExampleDriverReports) {
  const ScopedQdmiConf scopedConf;

  const Report report = probeDriver(exampleDriverOptions());

  EXPECT_EQ(report.driverPath, kExampleDriverV133Path);
  ASSERT_FALSE(report.sections.empty());
  for (const auto &section : report.sections) {
    EXPECT_FALSE(section.title.empty());
    EXPECT_FALSE(section.rows.empty());
  }
}

TEST(ProbeIntegrationTest, CoversEveryDevicePropertyOnThePublicInterface) {
  const ScopedQdmiConf scopedConf;

  const Report report = probeDriver(exampleDriverOptions());

  for (const std::string_view call :
       {"Device::deviceVersion()", "Device::libraryVersion()",
        "Device::status()", "Device::qubitsNum()", "Device::siteCount()",
        "Device::sites()", "Device::operations()", "Device::operationNames()",
        "Device::couplingMap()", "Device::needsCalibration()",
        "Device::pulseSupportLevel()", "Device::lengthUnit()",
        "Device::lengthScaleFactor()", "Device::durationUnit()",
        "Device::durationScaleFactor()", "Device::minAtomDistance()",
        "Device::supportedPayloadFormats()", "Device::queueLength()"}) {
    EXPECT_TRUE(hasRow(report, call)) << call;
  }
}

TEST(ProbeIntegrationTest, ReportsEveryCapabilityAsSupportedOrUnsupported) {
  const ScopedQdmiConf scopedConf;

  const Report report = probeDriver(exampleDriverOptions());

  for (const std::string_view call :
       {"Device::supports(Capability::Reattachment)",
        "Device::supports(Capability::BatchJobs)",
        "Device::supports(Capability::QueuePosition)",
        "Device::supports(Capability::QueueLength)"}) {
    EXPECT_TRUE(hasRow(report, call)) << call;
  }
  for (const auto &section : report.sections) {
    for (const auto &row : section.rows) {
      if (row.call.starts_with("Device::supports(")) {
        EXPECT_TRUE(row.verdict == Verdict::Supported ||
                    row.verdict == Verdict::Unsupported)
            << row.call;
      }
    }
  }
}

TEST(ProbeIntegrationTest, ProbesTheFirstSiteAndTheFirstOperation) {
  const ScopedQdmiConf scopedConf;

  const Report report = probeDriver(exampleDriverOptions());

  EXPECT_TRUE(hasRow(report, "Site[0]::index()"));
  EXPECT_TRUE(hasRow(report, "Site[0]::t1()"));
  EXPECT_TRUE(hasRow(report, "Site[0]::submoduleIndex()"));
  EXPECT_TRUE(hasRow(report, "Operation[0]::name()"));
  EXPECT_TRUE(hasRow(report, "Operation[0]::fidelity()"));
  EXPECT_TRUE(hasRow(report, "Operation[0]::meanShuttlingSpeed()"));
}

TEST(ProbeIntegrationTest, SkipsCustomPropertiesUnlessTheCallerNamesThem) {
  const ScopedQdmiConf scopedConf;

  const Report withoutFlag = probeDriver(exampleDriverOptions());
  ASSERT_TRUE(hasRow(withoutFlag, "Device::customProperty()"));
  for (const auto &section : withoutFlag.sections) {
    for (const auto &row : section.rows) {
      if (row.call == "Device::customProperty()") {
        EXPECT_EQ(row.verdict, Verdict::Skipped);
      }
    }
  }

  auto options = exampleDriverOptions();
  options.customProperties.push_back(
      {.index = 0, .type = mqss::submitter::probe::CustomPropertyType::String});
  const Report withFlag = probeDriver(options);
  EXPECT_TRUE(hasRow(withFlag, "Device::customProperty<std::string>(0)"));
  EXPECT_FALSE(hasRow(withFlag, "Device::customProperty()"));
}

TEST(ProbeIntegrationTest, ADeviceNameRestrictsTheReportToThatOneDevice) {
  const ScopedQdmiConf scopedConf;
  auto options = exampleDriverOptions();
  options.deviceName = "C++ Device with 5 qubits";

  const Report report = probeDriver(options);

  ASSERT_EQ(report.sections.size(), 1U);
  EXPECT_EQ(report.sections[0].title, "Device: `C++ Device with 5 qubits`");
}

TEST(ProbeIntegrationTest, AnUnknownDeviceNameProducesAnErrorRow) {
  const ScopedQdmiConf scopedConf;
  auto options = exampleDriverOptions();
  options.deviceName = "no such device";

  const Report report = probeDriver(options);

  ASSERT_EQ(report.sections.size(), 1U);
  ASSERT_EQ(report.sections[0].rows.size(), 1U);
  EXPECT_EQ(report.sections[0].rows[0].verdict, Verdict::Error);
}

TEST(ProbeIntegrationTest, AMissingDriverProducesAReportRatherThanACrash) {
  ProbeOptions options = exampleDriverOptions();
  options.driverPath = "/nonexistent/libdriver.so";

  const Report report = probeDriver(options);

  ASSERT_EQ(report.sections.size(), 1U);
  ASSERT_EQ(report.sections[0].rows.size(), 1U);
  EXPECT_EQ(report.sections[0].rows[0].call, "Client::loadDriver()");
  EXPECT_EQ(report.sections[0].rows[0].verdict, Verdict::Error);
  EXPECT_FALSE(renderMarkdown(report).empty());
}

TEST(ProbeIntegrationTest, CoversTheWholeJobAndResultSurface) {
  const ScopedQdmiConf scopedConf;

  const Report report = probeDriver(exampleDriverOptions());

  for (const std::string_view call : {"Device::createJob()",
                                      "Job::setPayload()",
                                      "Job::setNumShots()",
                                      "Job::submit()",
                                      "Job::id()",
                                      "Job::status()",
                                      "Job::wait()",
                                      "Job::queuePosition()",
                                      "Job::payloadFormat()",
                                      "Job::payload()",
                                      "Job::numShots()",
                                      "Job::counts()",
                                      "Job::shots()",
                                      "Job::denseStatevector()",
                                      "Job::denseProbabilities()",
                                      "Job::sparseStatevector()",
                                      "Job::sparseProbabilities()",
                                      "Device::retrieveJob()",
                                      "Device::createBatchJob()",
                                      "Job::cancel()",
                                      "Device::submitJob(Auto)",
                                      "[auto] Job::wait()"}) {
    EXPECT_TRUE(hasRow(report, call)) << call;
  }
  EXPECT_FALSE(hasRow(report, "Job probing"));
}

TEST(ProbeIntegrationTest, ANonEmptyTokenReachesTheJobInterface) {
  const ScopedQdmiConf scopedConf;

  const Report report = probeDriver(exampleDriverOptions());

  // The vendored example Driver grants READWRITE only for a non-empty TOKEN.
  // If the probe ever let the tokenless enumerating session be reused, this
  // row would come back error(PermissionDenied) instead.
  for (const auto &section : report.sections) {
    for (const auto &row : section.rows) {
      if (row.call == "Job::submit()") {
        EXPECT_EQ(row.verdict, Verdict::Supported) << row.detail;
      }
    }
  }
}

TEST(ProbeIntegrationTest, ADownstreamCallIsSkippedNotErroredWhenSubmitFailed) {
  const ScopedQdmiConf scopedConf;
  auto options = exampleDriverOptions();
  options.token = ""; // READONLY: the example Driver refuses the Job interface.

  const Report report = probeDriver(options);

  bool sawSkippedDownstreamRow = false;
  for (const auto &section : report.sections) {
    for (const auto &row : section.rows) {
      if (row.call == "Job::counts()") {
        EXPECT_EQ(row.verdict, Verdict::Skipped);
        EXPECT_FALSE(row.detail.empty());
        sawSkippedDownstreamRow = true;
      }
    }
  }
  EXPECT_TRUE(sawSkippedDownstreamRow);
}

TEST(ProbeIntegrationTest, TheWaitDeadlineIsHonoured) {
  const ScopedQdmiConf scopedConf;
  auto options = exampleDriverOptions();
  options.timeout = 1s;

  const auto before = std::chrono::steady_clock::now();
  const Report report = probeDriver(options);
  const auto elapsed = std::chrono::steady_clock::now() - before;

  EXPECT_TRUE(hasRow(report, "Job::wait()"));
  // A 1 s deadline per Device must not turn into a multi-second run.
  EXPECT_LT(elapsed, 30s);
}

} // namespace
