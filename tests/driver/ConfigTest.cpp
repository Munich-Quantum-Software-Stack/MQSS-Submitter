/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Config.cpp is compiled straight into this test, so the default path is
// injected and the real sysconfdir is never touched.

#include "Config.h"

#include "DriverTestSupport.h"

#include <cstddef>
#include <filesystem>
#include <gtest/gtest.h>
#include <sstream>
#include <string>

namespace mqss::qdmi_driver::testing {
namespace {

std::expected<std::vector<ConfiguredDevice>, ConfigError>
parse(const std::string &text) {
  std::istringstream input(text);
  return parseConfig(input);
}

TEST(Config, ParsesLibraryPrefixAndParameters) {
  const auto devices =
      parse("/opt/a/liba.so  A  TOKEN=abc BASEURL=https://qpu.example/api\n");
  ASSERT_TRUE(devices.has_value());
  ASSERT_EQ(devices->size(), 1U);
  const ConfiguredDevice &device = devices->front();
  EXPECT_EQ(device.library, "/opt/a/liba.so");
  EXPECT_EQ(device.prefix, "A");
  EXPECT_EQ(device.line, 1U);
  EXPECT_EQ(device.parameters.size(), 2U);
  EXPECT_EQ(device.parameters.at(DeviceParameter::Token), "abc");
  EXPECT_EQ(device.parameters.at(DeviceParameter::BaseUrl),
            "https://qpu.example/api");
}

TEST(Config, SkipsCommentsBlankLinesAndSurroundingWhitespace) {
  const auto devices = parse("# header\n"
                             "\n"
                             "   \t\n"
                             "\t  lib.so\tP  \n"
                             "  # indented comment\n"
                             "other.so Q\r\n");
  ASSERT_TRUE(devices.has_value());
  ASSERT_EQ(devices->size(), 2U);
  EXPECT_EQ((*devices)[0].library, "lib.so");
  EXPECT_EQ((*devices)[0].prefix, "P");
  EXPECT_EQ((*devices)[0].line, 4U);
  EXPECT_EQ((*devices)[1].library, "other.so");
  EXPECT_EQ((*devices)[1].prefix, "Q");
  EXPECT_EQ((*devices)[1].line, 6U);
}

TEST(Config, SplitsEachFieldAtItsFirstEquals) {
  const auto devices = parse("lib.so P TOKEN=YWJj=MTIs== CUSTOM3=a=b\n");
  ASSERT_TRUE(devices.has_value());
  EXPECT_EQ(devices->front().parameters.at(DeviceParameter::Token),
            "YWJj=MTIs==");
  EXPECT_EQ(devices->front().parameters.at(DeviceParameter::Custom3), "a=b");
}

TEST(Config, AcceptsEveryAllowedKey) {
  const auto devices = parse("lib.so P TOKEN=1 BASEURL=2 CUSTOM1=3 CUSTOM2=4 "
                             "CUSTOM3=5 CUSTOM4=6 CUSTOM5=7\n");
  ASSERT_TRUE(devices.has_value());
  const auto &parameters = devices->front().parameters;
  ASSERT_EQ(parameters.size(), 7U);
  EXPECT_EQ(parameters.at(DeviceParameter::Custom1), "3");
  EXPECT_EQ(parameters.at(DeviceParameter::Custom5), "7");
}

TEST(Config, KeepsRepeatedLibraryLinesAsSeparateDevices) {
  const auto devices = parse("lib.so P TOKEN=a\nlib.so P TOKEN=b\n");
  ASSERT_TRUE(devices.has_value());
  ASSERT_EQ(devices->size(), 2U);
  EXPECT_EQ((*devices)[0].parameters.at(DeviceParameter::Token), "a");
  EXPECT_EQ((*devices)[1].parameters.at(DeviceParameter::Token), "b");
}

struct BadConfig {
  const char *name;
  const char *text;
  std::size_t line;
};

class ConfigErrors : public ::testing::TestWithParam<BadConfig> {};

TEST_P(ConfigErrors, RejectsTheConfigAtTheRightLine) {
  const auto devices = parse(GetParam().text);
  ASSERT_FALSE(devices.has_value());
  EXPECT_EQ(devices.error().line, GetParam().line);
  EXPECT_FALSE(devices.error().reason.empty());
}

INSTANTIATE_TEST_SUITE_P(
    Config, ConfigErrors,
    ::testing::Values(
        BadConfig{"MissingPrefix", "lib.so\n", 1},
        BadConfig{"FieldWithoutEquals", "lib.so P TOKEN\n", 1},
        BadConfig{"UnknownKey", "lib.so P AUTHFILE=x\n", 1},
        BadConfig{"LowercaseKey", "lib.so P token=x\n", 1},
        BadConfig{"DuplicateKey", "lib.so P TOKEN=a TOKEN=b\n", 1},
        BadConfig{"EmptyValue", "lib.so P BASEURL=\n", 1},
        BadConfig{"CommentAfterFields", "lib.so P # note\n", 1},
        BadConfig{"ErrorOnALaterLine", "# c\nlib.so P\nbad.so\n", 3},
        BadConfig{"OnlyComments", "# only a comment\n\n", 0},
        BadConfig{"EmptyFile", "", 0}),
    [](const ::testing::TestParamInfo<BadConfig> &info) {
      return std::string(info.param.name);
    });

TEST(Config, ErrorReasonsNeverContainLineContents) {
  const auto duplicate = parse("lib.so P TOKEN=s3cr3t TOKEN=s3cr3t\n");
  ASSERT_FALSE(duplicate.has_value());
  EXPECT_EQ(duplicate.error().reason.find("s3cr3t"), std::string::npos);

  const auto noEquals = parse("lib.so P s3cr3t\n");
  ASSERT_FALSE(noEquals.has_value());
  EXPECT_EQ(noEquals.error().reason.find("s3cr3t"), std::string::npos);
}

TEST(ConfigLocation, UsesQdmiConfWhenSet) {
  const auto path = locateConfig("/etc/site/qdmi.conf", "/default/qdmi.conf");
  ASSERT_TRUE(path.has_value());
  EXPECT_EQ(*path, "/etc/site/qdmi.conf");
}

TEST(ConfigLocation, FallsBackToTheDefaultPathWhenUnset) {
  const auto path = locateConfig(nullptr, "/default/qdmi.conf");
  ASSERT_TRUE(path.has_value());
  EXPECT_EQ(*path, "/default/qdmi.conf");
}

TEST(ConfigLocation, RejectsAnEmptyQdmiConf) {
  const auto path = locateConfig("", "/default/qdmi.conf");
  ASSERT_FALSE(path.has_value());
  EXPECT_EQ(path.error().line, 0U);
}

TEST(ConfigLocation, LoadConfigReadsTheFileQdmiConfNames) {
  const TempConfig config("lib.so P\n");
  const ScopedEnv env("QDMI_CONF", config.path().c_str());
  const auto loaded = loadConfig("/nonexistent/default/qdmi.conf");
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->path, config.path());
  EXPECT_EQ(loaded->devices.size(), 1U);
}

TEST(ConfigLocation, LoadConfigUsesTheInjectedDefaultPath) {
  const TempConfig config("lib.so P\n");
  const ScopedEnv env("QDMI_CONF", nullptr);
  const auto loaded = loadConfig(config.path());
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->path, config.path());
}

TEST(ConfigLocation, LoadConfigRejectsAnEmptyQdmiConf) {
  const TempConfig config("lib.so P\n");
  const ScopedEnv env("QDMI_CONF", "");
  EXPECT_FALSE(loadConfig(config.path()).has_value());
}

TEST(ConfigLocation, LoadConfigReportsAMissingFileWithItsPath) {
  const ScopedEnv env("QDMI_CONF", "/nonexistent/mqss/qdmi.conf");
  const auto loaded = loadConfig("/unused");
  ASSERT_FALSE(loaded.has_value());
  EXPECT_EQ(loaded.error().path, "/nonexistent/mqss/qdmi.conf");
  EXPECT_EQ(loaded.error().line, 0U);
}

TEST(ConfigLocation, LoadConfigRejectsADirectory) {
  const std::string directory = std::filesystem::temp_directory_path();
  const ScopedEnv env("QDMI_CONF", directory.c_str());
  EXPECT_FALSE(loadConfig("/unused").has_value());
}

TEST(ConfigLocation, LoadConfigReportsParseErrorsWithThePath) {
  const TempConfig config("lib.so\n");
  const ScopedEnv env("QDMI_CONF", config.path().c_str());
  const auto loaded = loadConfig("/unused");
  ASSERT_FALSE(loaded.has_value());
  EXPECT_EQ(loaded.error().path, config.path());
  EXPECT_EQ(loaded.error().line, 1U);
}

} // namespace
} // namespace mqss::qdmi_driver::testing
