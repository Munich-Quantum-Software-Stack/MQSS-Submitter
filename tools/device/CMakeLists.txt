# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# DeviceCheck.cpp is a one-off manual diagnostic, not part of `check` or ctest:
# it talks to a QDMI Device directly (dlopen + dlsym on its own prefixed
# device_interface symbols), bypassing both this library's Driver/Device
# abstraction and the QDMI Driver interface entirely. Run it by hand via
# `./mqss_submitter_device_check` after building its target.

# Builds the fetched example Driver/Device fixtures (see
# cmake/FetchQDMIExampleDriverFixture.cmake) so
# MQSS_SUBMITTER_EXAMPLE_DEVICE_PATH_* below has a default to point at.
# Test-only machinery in spirit, but also included from tests/CMakeLists.txt --
# guarded so its real work (the ExternalProject_Add calls) only ever runs once
# no matter which includer reaches it first; its outputs are published as CACHE
# variables so every scope can read them regardless.
include(FetchQDMIExampleDriverFixture)

set(MQSS_SUBMITTER_DEVICE_CHECK_QDMI_VERSION
    "v1.3.3"
    CACHE STRING
          "QDMI Spec Version header set DeviceCheck.cpp is compiled against")
set_property(CACHE MQSS_SUBMITTER_DEVICE_CHECK_QDMI_VERSION
             PROPERTY STRINGS ${MQSS_SUBMITTER_QDMI_VERSIONS})
if(NOT MQSS_SUBMITTER_DEVICE_CHECK_QDMI_VERSION IN_LIST
   MQSS_SUBMITTER_QDMI_VERSIONS)
  message(
    FATAL_ERROR
      "MQSS_SUBMITTER_DEVICE_CHECK_QDMI_VERSION must be one of: ${MQSS_SUBMITTER_QDMI_VERSIONS}"
  )
endif()
string(REPLACE "." "_" _device_check_version_id
               "${MQSS_SUBMITTER_DEVICE_CHECK_QDMI_VERSION}")

# Defaults to the fetched QDMI example Device fixture for the selected Spec
# Version.
set(MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PATH
    "${MQSS_SUBMITTER_EXAMPLE_DEVICE_PATH_${_device_check_version_id}}"
    CACHE FILEPATH "Device .so DeviceCheck.cpp dlopen()s and talks to directly")

# The example Device fixture is always built under the "CXX" symbol prefix (see
# examples/device/CMakeLists.txt's `set(QDMI_PREFIX "CXX")` in every fetched
# QDMI version) -- this is also this option's default for any other Device .so,
# since it is by far the most common QDMI template default.
set(MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PREFIX
    "CXX"
    CACHE
      STRING
      "Symbol prefix DeviceCheck.cpp dlsym()s the Device's functions under, e.g. CXX_QDMI_device_initialize"
)

add_executable(mqss_submitter_device_check DeviceCheck.cpp)
target_link_libraries(
  mqss_submitter_device_check
  PRIVATE qdmi::${MQSS_SUBMITTER_DEVICE_CHECK_QDMI_VERSION} ${CMAKE_DL_LIBS})
target_compile_features(mqss_submitter_device_check PRIVATE cxx_std_23)
target_compile_definitions(
  mqss_submitter_device_check
  PRIVATE
    MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PATH="${MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PATH}"
    MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PREFIX="${MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PREFIX}"
)

# Only depend on (and thus build) the fetched example Device fixture when it is
# actually the configured target -- an overridden DEVICE_PATH points elsewhere
# and owes this target nothing.
if(MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PATH STREQUAL
   "${MQSS_SUBMITTER_EXAMPLE_DEVICE_PATH_${_device_check_version_id}}")
  add_dependencies(mqss_submitter_device_check
                   qdmi_${_device_check_version_id}_example_fixture)
endif()
