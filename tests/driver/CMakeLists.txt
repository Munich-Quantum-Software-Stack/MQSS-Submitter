# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# The mqss-qdmi-driver tests: one executable per Spec Version, each dlopen()ing
# that version's Driver binary and calling the client interface directly. Test
# names are prefixed with the version (`v1_3_3.Config.…`), since both
# executables define the same suites.
set(MQSS_QDMI_DRIVER_TEST_SOURCES
    BatchAllocationTest.cpp
    BatchListTest.cpp
    BatchPinsTest.cpp
    BatchRolesTest.cpp
    BatchSubmitTest.cpp
    ConfigTest.cpp
    DeviceQueryTest.cpp
    DriverInitFailureTest.cpp
    DriverInitTest.cpp
    DriverSymbolsTest.cpp
    JobParameterTest.cpp
    JobRegistryTest.cpp
    JobSubmitTest.cpp
    MulticoreDeviceTest.cpp
    SessionChildrenTest.cpp
    SessionInitTest.cpp
    SessionParameterTest.cpp
    ${PROJECT_SOURCE_DIR}/drivers/mqss-qdmi-driver/src/Config.cpp)

foreach(_qdmi_version IN ITEMS v1.3.2 v1.3.3)
  string(REGEX REPLACE "^v" "" _spec_version "${_qdmi_version}")
  string(REPLACE "." "_" _id "${_spec_version}")
  if(_spec_version VERSION_GREATER_EQUAL 1.3.3)
    set(_reattachment 1)
  else()
    set(_reattachment 0)
  endif()
  set(_target mqss_qdmi_driver_tests_v${_id})
  add_executable(${_target} ${MQSS_QDMI_DRIVER_TEST_SOURCES})
  target_link_libraries(${_target} PRIVATE qdmi::${_qdmi_version} GTest::gtest
                                           GTest::gtest_main ${CMAKE_DL_LIBS})
  target_include_directories(
    ${_target} PRIVATE ${PROJECT_SOURCE_DIR}/drivers/mqss-qdmi-driver/src
                       ${PROJECT_SOURCE_DIR}/tests)
  target_compile_features(${_target} PRIVATE cxx_std_23)
  target_compile_definitions(
    ${_target}
    PRIVATE
      MQSS_TEST_SPEC_VERSION="${_spec_version}"
      MQSS_TEST_HAS_REATTACHMENT=${_reattachment}
      MQSS_TEST_DRIVER_PATH="$<TARGET_FILE:mqss_qdmi_driver_v${_id}>"
      MQSS_TEST_DRIVER_HOOKS_PATH="$<TARGET_FILE:mqss_qdmi_driver_v${_id}_test_hooks>"
  )
  if(_id STREQUAL "1_3_3")
    set(_other_id 1_3_2)
  else()
    set(_other_id 1_3_3)
  endif()
  target_compile_definitions(
    ${_target}
    PRIVATE
      MQSS_TEST_MULTICORE_PATH="$<TARGET_FILE:mqss_test_multicore_device_v${_id}>"
      MQSS_TEST_MULTICORE_OTHER_VERSION_PATH="$<TARGET_FILE:mqss_test_multicore_device_v${_other_id}>"
      MQSS_TEST_MULTICORE_NO_REATTACHMENT_PATH="$<TARGET_FILE:mqss_test_multicore_device_v1_3_3_no_reattachment>"
      MQSS_TEST_EXAMPLE_DEVICE_PATH="${MQSS_SUBMITTER_EXAMPLE_DEVICE_PATH_v${_id}}"
  )
  add_dependencies(
    ${_target}
    mqss_test_multicore_device_v1_3_2
    mqss_test_multicore_device_v1_3_3
    mqss_test_multicore_device_v1_3_3_no_reattachment
    ${MQSS_SUBMITTER_FIXTURE_DEPENDENCY_TARGETS})
  add_dependencies(${_target} mqss_qdmi_driver_v${_id}
                   mqss_qdmi_driver_v${_id}_test_hooks)
  gtest_discover_tests(${_target} TEST_PREFIX "v${_id}.")
endforeach()
