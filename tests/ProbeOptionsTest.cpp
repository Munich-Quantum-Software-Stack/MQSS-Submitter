/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <array>
#include <gtest/gtest.h>
#include <probe/ProbeOptions.h>
#include <span>
#include <string_view>
#include <vector>

namespace {

using mqss::submitter::probe::CustomPropertyType;
using mqss::submitter::probe::parseOptions;

auto parse(std::vector<std::string_view> args) {
  return parseOptions(std::span<const std::string_view>(args));
}

TEST(ProbeOptionsTest, TheDriverPathIsTheOnlyRequiredArgument) {
  const auto options = parse({"/tmp/libdriver.so"});

  ASSERT_TRUE(options.has_value());
  EXPECT_EQ(options->driverPath, "/tmp/libdriver.so");
  EXPECT_EQ(options->timeout.count(), 5);
  EXPECT_EQ(options->shotCount, 100U);
  EXPECT_FALSE(options->outPath.has_value());
  EXPECT_TRUE(options->customProperties.empty());
  EXPECT_FALSE(options->helpRequested);
}

TEST(ProbeOptionsTest, TheDefaultTokenIsNonEmptySoDriversGrantReadWrite) {
  const auto options = parse({"/tmp/libdriver.so"});

  ASSERT_TRUE(options.has_value());
  EXPECT_FALSE(options->token.empty());
}

TEST(ProbeOptionsTest, MissingDriverPathIsRejected) {
  const auto options = parse({});

  ASSERT_FALSE(options.has_value());
  EXPECT_NE(options.error().find("driver"), std::string::npos);
}

TEST(ProbeOptionsTest, EveryFlagIsParsed) {
  const auto options =
      parse({"--token", "secret", "--timeout-s", "25", "--shots", "7", "--out",
             "/tmp/report.md", "--device", "my_device", "/tmp/libdriver.so"});

  ASSERT_TRUE(options.has_value());
  EXPECT_EQ(options->token, "secret");
  EXPECT_EQ(options->timeout.count(), 25);
  EXPECT_EQ(options->shotCount, 7U);
  ASSERT_TRUE(options->outPath.has_value());
  EXPECT_EQ(*options->outPath, "/tmp/report.md");
  ASSERT_TRUE(options->deviceName.has_value());
  EXPECT_EQ(*options->deviceName, "my_device");
}

TEST(ProbeOptionsTest, DeviceNameIsUnsetWhenNotPassed) {
  const auto options = parse({"/tmp/libdriver.so"});

  ASSERT_TRUE(options.has_value());
  EXPECT_FALSE(options->deviceName.has_value());
}

TEST(ProbeOptionsTest, CustomPropertyRequestsAccumulateWithTheirTypes) {
  const auto options =
      parse({"--custom-property", "0:string", "--custom-property", "3:uint64",
             "--custom-property", "9:double", "/tmp/libdriver.so"});

  ASSERT_TRUE(options.has_value());
  ASSERT_EQ(options->customProperties.size(), 3U);
  EXPECT_EQ(options->customProperties[0].index, 0);
  EXPECT_EQ(options->customProperties[0].type, CustomPropertyType::String);
  EXPECT_EQ(options->customProperties[1].index, 3);
  EXPECT_EQ(options->customProperties[1].type, CustomPropertyType::UInt64);
  EXPECT_EQ(options->customProperties[2].index, 9);
  EXPECT_EQ(options->customProperties[2].type, CustomPropertyType::Double);
}

TEST(ProbeOptionsTest, MalformedCustomPropertyIsRejectedWithTheOffendingValue) {
  for (const std::string_view bad : {"nope", "1:bogus", ":string", "1:"}) {
    const auto options = parse({"--custom-property", bad, "/tmp/libdriver.so"});

    ASSERT_FALSE(options.has_value()) << bad;
    EXPECT_NE(options.error().find(bad), std::string::npos) << bad;
  }
}

TEST(ProbeOptionsTest, AFlagMissingItsValueIsRejected) {
  const auto options = parse({"/tmp/libdriver.so", "--timeout-s"});

  ASSERT_FALSE(options.has_value());
  EXPECT_NE(options.error().find("--timeout-s"), std::string::npos);
}

TEST(ProbeOptionsTest, NonNumericTimeoutAndShotsAreRejected) {
  EXPECT_FALSE(parse({"--timeout-s", "soon", "/tmp/d.so"}).has_value());
  EXPECT_FALSE(parse({"--shots", "many", "/tmp/d.so"}).has_value());
}

TEST(ProbeOptionsTest, HelpShortCircuitsTheMissingDriverPath) {
  const auto options = parse({"--help"});

  ASSERT_TRUE(options.has_value());
  EXPECT_TRUE(options->helpRequested);
}

TEST(ProbeOptionsTest, AnUnknownFlagIsRejected) {
  const auto options = parse({"--wat", "/tmp/libdriver.so"});

  ASSERT_FALSE(options.has_value());
  EXPECT_NE(options.error().find("--wat"), std::string::npos);
}

TEST(ProbeOptionsTest, ASecondPositionalArgumentIsRejected) {
  const auto options = parse({"/tmp/a.so", "/tmp/b.so"});

  ASSERT_FALSE(options.has_value());
}

} // namespace
