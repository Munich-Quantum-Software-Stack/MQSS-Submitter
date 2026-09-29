# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Consumed via add_subdirectory, mqss-submitter leaves
# MQSS_SUBMITTER_BUILD_DRIVER off and defines no Driver target. Configure only;
# CI's driver-off job runs it.

cmake_minimum_required(VERSION 3.40)
project(mqss-submitter-subproject LANGUAGES CXX)

set(MQSS_SUBMITTER_SOURCE_DIR
    ""
    CACHE PATH "The mqss-submitter source tree")
add_subdirectory(${MQSS_SUBMITTER_SOURCE_DIR} mqss-submitter)

if(MQSS_SUBMITTER_BUILD_DRIVER OR TARGET mqss_qdmi_driver_v1_3_3)
  message(FATAL_ERROR "a subproject builds the Driver by default")
endif()
message(STATUS "subproject: the Driver is off by default")
