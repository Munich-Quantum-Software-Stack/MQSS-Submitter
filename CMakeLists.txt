# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

cmake_minimum_required(VERSION 3.40)

project(
  mqss-submitter
  LANGUAGES CXX
  DESCRIPTION
    "MQSS Submitter — one stable interface over versioned QDMI drivers")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE
      Debug
      CACHE STRING "Build type" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(FetchQDMI)
include(FetchMQSSIntegrationDeploymentFramework)

add_subdirectory(src)

option(MQSS_SUBMITTER_BUILD_TESTS "Build the mqss-submitter test suite" ON)
if(MQSS_SUBMITTER_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# clang-tidy needs a configured compile_commands.json, so it is wired into the
# build instead.
add_custom_target(
  tidy-check
  COMMAND find ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src -name "*.cpp"
          | xargs -r clang-tidy -p ${CMAKE_BINARY_DIR}
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  DEPENDS mqss::mqss
  COMMENT "Running clang-tidy")

add_custom_target(
  check
  COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
  DEPENDS mqss_submitter_tests tidy-check
  COMMENT "Build, test and tidy-check")
