/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <array>
#include <cstdint>
#include <expected>
#include <gtest/gtest.h>
#include <mqss/submitter/Error.h>
#include <optional>
#include <probe/Report.h>
#include <probe/Verdicts.h>
#include <set>
#include <string>
#include <string_view>

namespace {

using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::probe::renderMarkdown;
using mqss::submitter::probe::Report;
using mqss::submitter::probe::Row;
using mqss::submitter::probe::rowFrom;
using mqss::submitter::probe::rowFromError;
using mqss::submitter::probe::rowFromOptional;
using mqss::submitter::probe::rowFromVoid;
using mqss::submitter::probe::Section;
using mqss::submitter::probe::skippedRow;
using mqss::submitter::probe::toString;
using mqss::submitter::probe::Verdict;

TEST(ProbeReportTest, RendersHeaderWithDriverPathAndDeviceCount) {
  const Report report{.driverPath = "/tmp/libdriver.so",
                      .sections = {Section{.title = "Device: `alpha`"},
                                   Section{.title = "Device: `beta`"}}};

  const std::string markdown = renderMarkdown(report);

  EXPECT_NE(markdown.find("# QDMI Driver probe report"), std::string::npos);
  EXPECT_NE(markdown.find("- Driver: `/tmp/libdriver.so`"), std::string::npos);
  EXPECT_NE(markdown.find("- Devices probed: 2"), std::string::npos);
  EXPECT_NE(markdown.find("## Device: `alpha`"), std::string::npos);
  EXPECT_NE(markdown.find("## Device: `beta`"), std::string::npos);
}

TEST(ProbeReportTest, RendersOneTableRowPerProbedCallWithEachVerdict) {
  const Report report{
      .driverPath = "/tmp/libdriver.so",
      .sections = {
          Section{.title = "Device: `alpha`",
                  .rows = {
                      Row{.call = "Device::qubitsNum()",
                          .verdict = Verdict::Supported,
                          .detail = "5"},
                      Row{.call = "Device::queueLength()",
                          .verdict = Verdict::Unsupported,
                          .detail = "not available on this Spec Version"},
                      Row{.call = "Job::submit()",
                          .verdict = Verdict::Error,
                          .errorCode = "PermissionDenied",
                          .detail = "session is READONLY"},
                      Row{.call = "Device::customProperty()",
                          .verdict = Verdict::Skipped,
                          .detail = "pass --custom-property N:type"},
                  }}}};

  const std::string markdown = renderMarkdown(report);

  EXPECT_NE(markdown.find("| Call | Verdict | Detail |"), std::string::npos);
  EXPECT_NE(markdown.find("| `Device::qubitsNum()` | supported | 5 |"),
            std::string::npos);
  EXPECT_NE(markdown.find("| `Device::queueLength()` | unsupported | not "
                          "available on this Spec Version |"),
            std::string::npos);
  EXPECT_NE(markdown.find("| `Job::submit()` | error(PermissionDenied) | "
                          "session is READONLY |"),
            std::string::npos);
  EXPECT_NE(markdown.find("| `Device::customProperty()` | skipped | pass "
                          "--custom-property N:type |"),
            std::string::npos);
}

TEST(ProbeReportTest, EscapesPipesAndFlattensNewlinesSoTablesStayValid) {
  const Report report{
      .driverPath = "/tmp/libdriver.so",
      .sections = {Section{.title = "Device: `alpha`",
                           .rows = {Row{.call = "Device::status()",
                                        .verdict = Verdict::Error,
                                        .errorCode = "Fatal",
                                        .detail = "a | b\nc"}}}}};

  const std::string markdown = renderMarkdown(report);

  EXPECT_NE(markdown.find("| `Device::status()` | error(Fatal) | a \\| b c |"),
            std::string::npos);
}

TEST(ProbeReportTest, OmitsTheTableForASectionWithNoRows) {
  const Report report{.driverPath = "/tmp/libdriver.so",
                      .sections = {Section{.title = "Device: `alpha`"}}};

  EXPECT_EQ(renderMarkdown(report).find("| Call |"), std::string::npos);
}

TEST(ProbeVerdictsTest, AValueBecomesSupportedWithTheFormattedValueAsDetail) {
  const std::expected<std::uint64_t, Error> result = 5U;

  const auto row =
      rowFrom("Device::qubitsNum()", result,
              [](std::uint64_t value) { return std::to_string(value); });

  EXPECT_EQ(row.call, "Device::qubitsNum()");
  EXPECT_EQ(row.verdict, Verdict::Supported);
  EXPECT_EQ(row.detail, "5");
  EXPECT_TRUE(row.errorCode.empty());
}

TEST(ProbeVerdictsTest,
     NotSupportedAndNotImplementedBecomeUnsupportedNotError) {
  for (const ErrorCode code :
       {ErrorCode::NotSupported, ErrorCode::NotImplemented}) {
    const std::expected<std::uint64_t, Error> result =
        std::unexpected(Error{code, "absent on this Spec Version"});

    const auto row =
        rowFrom("Device::queueLength()", result,
                [](std::uint64_t value) { return std::to_string(value); });

    EXPECT_EQ(row.verdict, Verdict::Unsupported);
    EXPECT_EQ(row.detail, "absent on this Spec Version");
    EXPECT_TRUE(row.errorCode.empty());
  }
}

TEST(ProbeVerdictsTest, AnyOtherErrorCodeBecomesErrorCarryingItsName) {
  const std::expected<std::uint64_t, Error> result = std::unexpected(
      Error{ErrorCode::PermissionDenied, "session is READONLY"});

  const auto row = rowFrom("Job::submit()", result, [](std::uint64_t value) {
    return std::to_string(value);
  });

  EXPECT_EQ(row.verdict, Verdict::Error);
  EXPECT_EQ(row.errorCode, "PermissionDenied");
  EXPECT_EQ(row.detail, "session is READONLY");
}

TEST(ProbeVerdictsTest, EveryErrorCodeHasADistinctPrintableName) {
  const std::array codes{
      ErrorCode::Fatal,           ErrorCode::OutOfMem,
      ErrorCode::NotImplemented,  ErrorCode::LibNotFound,
      ErrorCode::NotFound,        ErrorCode::OutOfRange,
      ErrorCode::InvalidArgument, ErrorCode::PermissionDenied,
      ErrorCode::NotSupported,    ErrorCode::BadState,
      ErrorCode::Timeout,         ErrorCode::WarnGeneral};
  std::set<std::string_view> names;
  for (const ErrorCode code : codes) {
    const std::string_view name = toString(code);
    EXPECT_FALSE(name.empty());
    EXPECT_NE(name, "Unknown");
    names.insert(name);
  }
  EXPECT_EQ(names.size(), codes.size());
}

TEST(ProbeVerdictsTest, AVoidSuccessCarriesTheCallerSuppliedDetail) {
  const std::expected<void, Error> result{};

  const auto row = rowFromVoid("Job::cancel()", result, "cancelled");

  EXPECT_EQ(row.verdict, Verdict::Supported);
  EXPECT_EQ(row.detail, "cancelled");
}

TEST(ProbeVerdictsTest, AnEmptyOptionalIsUnsupportedRatherThanAnError) {
  const std::optional<std::uint64_t> absent;
  const std::optional<std::uint64_t> present = 3U;
  const auto formatter = [](std::uint64_t value) {
    return std::to_string(value);
  };

  EXPECT_EQ(rowFromOptional("Site::index()", absent, formatter).verdict,
            Verdict::Unsupported);
  EXPECT_EQ(rowFromOptional("Site::index()", absent, formatter).detail,
            "not reported by this Device");
  EXPECT_EQ(rowFromOptional("Site::index()", present, formatter).verdict,
            Verdict::Supported);
  EXPECT_EQ(rowFromOptional("Site::index()", present, formatter).detail, "3");
}

TEST(ProbeVerdictsTest, ASkippedRowKeepsTheReasonAsItsDetail) {
  const auto row =
      skippedRow("Device::customProperty()", "pass --custom-property N:type");

  EXPECT_EQ(row.verdict, Verdict::Skipped);
  EXPECT_EQ(row.detail, "pass --custom-property N:type");
}

} // namespace
