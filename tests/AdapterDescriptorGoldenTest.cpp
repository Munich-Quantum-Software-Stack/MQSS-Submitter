/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <fstream>
#include <gtest/gtest.h>
#include <internal/AdapterDescriptorGolden.h>
#include <internal/adapters/AdapterFactories.h>
#include <sstream>
#include <string>

namespace {

using mqss::submitter::internal::describeAdapter_1_2_0;
using mqss::submitter::internal::describeAdapter_1_2_1;
using mqss::submitter::internal::describeAdapter_1_2_2;
using mqss::submitter::internal::describeAdapter_1_3_0;
using mqss::submitter::internal::describeAdapter_1_3_1;
using mqss::submitter::internal::describeAdapter_1_3_2;
using mqss::submitter::internal::describeAdapter_1_3_3;
using mqss::submitter::internal::toGoldenString;

std::string readGoldenFile(const std::string &name) {
  std::ifstream file(std::string(MQSS_SUBMITTER_GOLDEN_DIR) + "/" + name);
  std::ostringstream contents;
  contents << file.rdbuf();
  return contents.str();
}

TEST(AdapterDescriptorGolden, Version1_3_3MatchesItsCheckedInGoldenFile) {
  EXPECT_EQ(toGoldenString(describeAdapter_1_3_3()),
            readGoldenFile("adapter_descriptor_1_3_3.txt"));
}

TEST(AdapterDescriptorGolden, Version1_2_0MatchesItsCheckedInGoldenFile) {
  EXPECT_EQ(toGoldenString(describeAdapter_1_2_0()),
            readGoldenFile("adapter_descriptor_1_2_0.txt"));
}

TEST(AdapterDescriptorGolden, Version1_2_1MatchesItsCheckedInGoldenFile) {
  EXPECT_EQ(toGoldenString(describeAdapter_1_2_1()),
            readGoldenFile("adapter_descriptor_1_2_1.txt"));
}

TEST(AdapterDescriptorGolden, Version1_2_2MatchesItsCheckedInGoldenFile) {
  EXPECT_EQ(toGoldenString(describeAdapter_1_2_2()),
            readGoldenFile("adapter_descriptor_1_2_2.txt"));
}

TEST(AdapterDescriptorGolden, Version1_3_0MatchesItsCheckedInGoldenFile) {
  EXPECT_EQ(toGoldenString(describeAdapter_1_3_0()),
            readGoldenFile("adapter_descriptor_1_3_0.txt"));
}

TEST(AdapterDescriptorGolden, Version1_3_1MatchesItsCheckedInGoldenFile) {
  EXPECT_EQ(toGoldenString(describeAdapter_1_3_1()),
            readGoldenFile("adapter_descriptor_1_3_1.txt"));
}

TEST(AdapterDescriptorGolden, Version1_3_2MatchesItsCheckedInGoldenFile) {
  EXPECT_EQ(toGoldenString(describeAdapter_1_3_2()),
            readGoldenFile("adapter_descriptor_1_3_2.txt"));
}

} // namespace
