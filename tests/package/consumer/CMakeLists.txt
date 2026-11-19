# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# A consumer of an installed mqss-submitter. Not part of the main build:
# tests/package/check-package.sh configures it against an install.
#
# MQSS_CONSUMER_DRIVER=REQUIRED (default): find_package(... REQUIRED COMPONENTS
# ${MQSS_CONSUMER_COMPONENTS}), then build a program that loads the installed
# Driver by its imported target's path. MQSS_CONSUMER_DRIVER=OPTIONAL:
# find_package(... OPTIONAL_COMPONENTS driver) and check
# mqss-submitter_driver_FOUND against MQSS_CONSUMER_EXPECT_DRIVER.

cmake_minimum_required(VERSION 3.40)
project(mqss-submitter-consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(MQSS_CONSUMER_DRIVER
    REQUIRED
    CACHE STRING "How the driver component is requested: REQUIRED or OPTIONAL")
option(MQSS_CONSUMER_EXPECT_DRIVER
       "With OPTIONAL: whether the driver component should be found" OFF)
set(MQSS_CONSUMER_COMPONENTS
    driver
    CACHE STRING "With REQUIRED: the required components")

if(MQSS_CONSUMER_DRIVER STREQUAL "OPTIONAL")
  find_package(mqss-submitter CONFIG REQUIRED OPTIONAL_COMPONENTS driver)
  if(MQSS_CONSUMER_EXPECT_DRIVER AND NOT mqss-submitter_driver_FOUND)
    message(FATAL_ERROR "the driver component is installed but not found")
  endif()
  if(NOT MQSS_CONSUMER_EXPECT_DRIVER AND mqss-submitter_driver_FOUND)
    message(FATAL_ERROR "the driver component is found but not installed")
  endif()
  message(STATUS "mqss-submitter_driver_FOUND=${mqss-submitter_driver_FOUND}")
  return()
endif()

find_package(mqss-submitter CONFIG REQUIRED
             COMPONENTS ${MQSS_CONSUMER_COMPONENTS})

add_executable(mqss-submitter-consumer main.cpp)
target_link_libraries(mqss-submitter-consumer PRIVATE mqss::submitter)
target_compile_definitions(
  mqss-submitter-consumer
  PRIVATE MQSS_CONSUMER_DRIVER_PATH="$<TARGET_FILE:mqss::qdmi_driver_v1_3_3>")
