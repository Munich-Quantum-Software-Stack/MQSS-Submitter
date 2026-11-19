# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

cmake_minimum_required(VERSION 3.40)

project(
  mqss-submitter
  VERSION 0.0.1
  LANGUAGES CXX
  DESCRIPTION
    "MQSS Submitter — one stable interface over versioned QDMI drivers")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# This project uses no C++20/23 modules, but CMake >= 3.28 auto-detects GCC's
# module dependency-scanning support from the C++ standard alone and emits
# scanning-only flags (-fdeps-format=p1689r5, -fmodule-mapper=..., -fmodules-ts)
# straight into compile_commands.json; clang-tidy's Clang driver then rejects
# them as unknown arguments before it can run any check. Turning scanning off
# keeps compile_commands.json to the flags GCC/clang-tidy actually need.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE
      Debug
      CACHE STRING "Build type" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
include(FetchQDMI)
include(FetchMQSSIntegrationDeploymentFramework)

add_subdirectory(src)
include(cmake/install.cmake)

# The mqss-qdmi-driver QDMI Driver (drivers/mqss-qdmi-driver). On for a
# top-level build (the devcontainer, CI); off when this project is consumed via
# FetchContent/add_subdirectory. Nothing but the Driver, its fixtures and tests,
# and the tidy/check wiring below depends on it. Declared before tests/, which
# reads it: on a first configure it is not yet in the cache.
option(MQSS_SUBMITTER_BUILD_DRIVER "Build the mqss-qdmi-driver QDMI Driver"
       ${PROJECT_IS_TOP_LEVEL})

# tests/ is added before tools/ (tools/device links a Device fixture that
# tests/CMakeLists.txt's own include(FetchQDMIExampleDriverFixture) also builds
# -- see cmake/FetchQDMIExampleDriverFixture.cmake's include_guard). The QDMI
# example Driver's config-file loader only trusts a qdmi.conf living under a
# running process's own working directory, and ctest always runs
# mqss_submitter_tests from its own binary directory, so that build must be the
# one under tests/, not tools/device/ -- which requires tests/ to trigger it
# first.
option(MQSS_SUBMITTER_BUILD_TESTS "Build the mqss-submitter test suite" ON)
if(MQSS_SUBMITTER_BUILD_TESTS)
  include(FetchGTest)
  enable_testing()
  add_subdirectory(tests)
endif()

if(MQSS_SUBMITTER_BUILD_DRIVER)
  add_subdirectory(drivers)
endif()

option(MQSS_SUBMITTER_BUILD_TOOLS "Build the mqss-submitter command-line tools"
       ON)
if(MQSS_SUBMITTER_BUILD_TOOLS)
  add_subdirectory(tools)
endif()

set(_tidy_roots ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/src)
if(MQSS_SUBMITTER_BUILD_DRIVER)
  list(APPEND _tidy_roots ${PROJECT_SOURCE_DIR}/drivers)
endif()

# clang-tidy needs a configured compile_commands.json, so it is wired into the
# build instead.
add_custom_target(
  tidy-check
  COMMAND find ${_tidy_roots} -name "*.cpp" | xargs -r clang-tidy -p
          ${CMAKE_BINARY_DIR}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  DEPENDS mqss::mqss
  COMMENT "Running clang-tidy")

set(_check_dependencies
    mqss_submitter_tests tidy-check qdmi_bootstrap_subset_signature_checks
    mirrored_constants_signature_checks)
if(MQSS_SUBMITTER_BUILD_TOOLS)
  list(APPEND _check_dependencies mqss-submitter-probe)
endif()
if(MQSS_SUBMITTER_BUILD_DRIVER)
  list(APPEND _check_dependencies mqss_qdmi_driver_v1_3_2
       mqss_qdmi_driver_v1_3_3)
  if(MQSS_SUBMITTER_BUILD_TESTS)
    list(APPEND _check_dependencies mqss_qdmi_driver_tests_v1_3_2
         mqss_qdmi_driver_tests_v1_3_3)
  endif()
endif()

add_custom_target(
  check
  COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
  DEPENDS ${_check_dependencies}
  COMMENT "Build, test and tidy-check")
