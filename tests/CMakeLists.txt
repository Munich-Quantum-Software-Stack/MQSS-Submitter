# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

find_package(GTest REQUIRED)

add_executable(mqss_submitter_tests BootstrapTest.cpp)
target_link_libraries(
  mqss_submitter_tests PRIVATE mqss_submitter mqss::mqss GTest::gtest
                               GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(mqss_submitter_tests)
