# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

cmake_minimum_required(VERSION 3.25)

find_package(GTest REQUIRED)

# Seven real driver/device fixtures for the test suite below. Included from here
# rather than from the top-level CMakeLists.txt: this file only runs at all when
# MQSS_SUBMITTER_BUILD_TESTS is ON, so a FetchContent consumer that only wants
# the library never pays for the ExternalProject driver builds this defines.
include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/QdmiTestDrivers.cmake)

add_subdirectory(unit)

# tests/package is a standalone project, deliberately not add_subdirectory'd:
# the point is to configure it with no knowledge of this build, proving the
# installed mqss::submitter package is consumable on its own.
#
# Only registered when this is the top-level project. When embedded (QRM&CI
# today), there is no separate install tree for this subdirectory alone --
# `cmake --install` always covers the whole enclosing build -- so the embedding
# project runs its own equivalent PackageConsumer test against its own build
# root instead (see its tests/package/). Registering this one too in that case
# would collide on the test name and test the wrong build.
if(PROJECT_IS_TOP_LEVEL)
  add_test(NAME PackageConsumer
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/package/run.sh
                   ${PROJECT_BINARY_DIR})
endif()
