# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

add_executable(
  mqss_submitter_tests
  AdapterDescriptor12FamilyTest.cpp
  AdapterDescriptor_1_3_1_Test.cpp
  AdapterDescriptor_1_3_2_Test.cpp
  AdapterDescriptor_1_3_3_Test.cpp
  AdapterDescriptorGoldenTest.cpp
  AdapterDescriptorTest.cpp
  AdapterRegistryTest.cpp
  AllVersionsFixtureSmokeTest.cpp
  BootstrapTest.cpp
  CheckedListReadTest.cpp
  ChildDevicesLoadTest.cpp
  ChildDevicesTest.cpp
  ChildDiscoveryTest.cpp
  DeviceAnswerValidationTest.cpp
  DevicePropertiesTest.cpp
  DriverImplAllocationFailureTest.cpp
  DriverImplTest.cpp
  DriverLifecycleTest.cpp
  ErrorTest.cpp
  HandlesTest.cpp
  InstrumentedScenarioTest.cpp
  JobLifecycleTest.cpp
  JobPlacementTest.cpp
  ProbeIntegrationTest.cpp
  ProbeOptionsTest.cpp
  ProbePayloadsTest.cpp
  ProbeReportTest.cpp
  ReattachmentAndBatchJobsTest.cpp
  ResultsTest.cpp
  ScaledValueTest.cpp
  ScopedTempPathTest.cpp
  SessionAuthTest.cpp
  SiteOperationPropertiesTest.cpp
  SpecVersionBootstrapTest.cpp)
target_link_libraries(
  mqss_submitter_tests
  PRIVATE mqss_submitter mqss_submitter_probe_lib mqss::mqss GTest::gtest
          GTest::gtest_main ${CMAKE_DL_LIBS})
# See src/CMakeLists.txt: `src/internal/` is never part of the installed public
# interface, so tests that need it add this include root themselves.
target_include_directories(mqss_submitter_tests
                           PRIVATE ${PROJECT_SOURCE_DIR}/src)
# SessionAuthTest.cpp's structural check needs the installable public headers'
# own path, since it scans them to confirm none declares or exposes a `Session`
# type -- something `src/internal/`'s own include root can't stand in for.
target_compile_definitions(
  mqss_submitter_tests
  PRIVATE
    MQSS_SUBMITTER_PUBLIC_INCLUDE_DIR="${PROJECT_SOURCE_DIR}/include/mqss/submitter"
    MQSS_SUBMITTER_GOLDEN_DIR="${PROJECT_SOURCE_DIR}/tests/golden")

# A hand-written, instrumented Driver double (not the real example Driver): see
# tests/fixtures/InstrumentedDriver.cpp. Built as a real, dlopen-loadable
# MODULE, never linked into the test binary.
add_library(mqss_test_instrumented_driver MODULE
            fixtures/InstrumentedDriver.cpp)
set_target_properties(mqss_test_instrumented_driver
                      PROPERTIES CXX_VISIBILITY_PRESET default)

# Builds the real, vendored QDMI example Driver/Device of every supported Spec
# Version as real shared libraries for the happy-path tests, and generates
# generated/FixturePaths.h with every fixture's build-time path.
include(FetchQDMIExampleDriverFixture)
target_include_directories(mqss_submitter_tests
                           PRIVATE ${MQSS_SUBMITTER_GENERATED_DIR})
add_dependencies(mqss_submitter_tests
                 ${MQSS_SUBMITTER_FIXTURE_DEPENDENCY_TARGETS})

include(GoogleTest)
gtest_discover_tests(mqss_submitter_tests)

# Exhaustiveness check: each src/internal/adapters/AdapterDescriptor_*.cpp
# static_asserts its recorded enumerator values and _MAX sentinels against its
# version's real header, so building `mqss_submitter` (which `check` depends on)
# exercises all of them; no separate target is needed.

# The frozen bootstrap subset assumes 5 function signatures are identical across
# every supported Spec Version. Compile the same static_assert-only source once
# per version, each against that version's own vendored header, so a future
# divergence fails the build instead of surfacing as a crash inside vendor code.
add_custom_target(qdmi_bootstrap_subset_signature_checks)
foreach(_qdmi_version IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "." "_" _qdmi_version_id "${_qdmi_version}")
  set(_check_target "qdmi_bootstrap_subset_signature_check_${_qdmi_version_id}")
  add_library(${_check_target} OBJECT qdmi/BootstrapSubsetSignatureCheck.cpp)
  target_link_libraries(${_check_target} PRIVATE qdmi::${_qdmi_version})
  target_compile_features(${_check_target} PRIVATE cxx_std_23)
  add_dependencies(qdmi_bootstrap_subset_signature_checks ${_check_target})
endforeach()

# Broader sibling check: every QDMI enumerator this library's shared,
# non-version-templated code hand-mirrors as a bare `constexpr int` is assumed
# stable across every supported Spec Version. Compile the same
# static_assert-only source once per version, each against that version's own
# vendored header, so a future divergence fails the build here instead of a live
# call silently doing the wrong thing.
add_custom_target(mirrored_constants_signature_checks)
foreach(_qdmi_version IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "." "_" _qdmi_version_id "${_qdmi_version}")
  set(_check_target "mirrored_constants_signature_check_${_qdmi_version_id}")
  add_library(${_check_target} OBJECT qdmi/MirroredConstantsSignatureCheck.cpp)
  target_link_libraries(${_check_target} PRIVATE qdmi::${_qdmi_version})
  target_compile_features(${_check_target} PRIVATE cxx_std_23)
  add_dependencies(mirrored_constants_signature_checks ${_check_target})
endforeach()

# The per-version mapping tables rely on this: an entry gated to a Spec Version
# band the active filter isn't compiled under must be unnameable, not merely
# unused. Checked here at configure time with fake versions, in both directions.
try_compile(
  MQSS_ADAPTER_MAPPING_TABLE_COMPILES_UNDER_NEWER_FILTER SOURCES
  ${PROJECT_SOURCE_DIR}/tests/AdapterMappingTableFilterCheck.cpp
  COMPILE_DEFINITIONS "-DMQSS_FAKE_SPEC_MINOR=2" CXX_STANDARD 23 NO_CACHE)
if(NOT MQSS_ADAPTER_MAPPING_TABLE_COMPILES_UNDER_NEWER_FILTER)
  message(
    FATAL_ERROR
      "AdapterMappingTableFilterCheck: a newer-filter entry failed to compile under its own version band"
  )
endif()

try_compile(
  MQSS_ADAPTER_MAPPING_TABLE_LEAKS_TO_OLDER_FILTER SOURCES
  ${PROJECT_SOURCE_DIR}/tests/AdapterMappingTableFilterCheck.cpp
  COMPILE_DEFINITIONS "-DMQSS_FAKE_SPEC_MINOR=1" CXX_STANDARD 23 NO_CACHE)
if(MQSS_ADAPTER_MAPPING_TABLE_LEAKS_TO_OLDER_FILTER)
  message(
    FATAL_ERROR
      "AdapterMappingTableFilterCheck: a newer-only entry compiled successfully under an older version filter -- preprocessor filtering is broken"
  )
endif()

# The mqss-qdmi-driver tests and their device library fixtures exist only when
# the Driver is built.
if(MQSS_SUBMITTER_BUILD_DRIVER)
  # The multicore test device library: a Parent Device with two Child Devices,
  # device prefix MC. Built per Spec Version, plus a 1.3.3 variant without the
  # re-attachment symbol. A real dlopen-able MODULE, like the
  # InstrumentedDriver.
  function(mqss_add_multicore_device target qdmi_version reattachment)
    string(REGEX REPLACE "^v" "" _spec_version "${qdmi_version}")
    add_library(${target} MODULE fixtures/MulticoreDevice.cpp)
    target_link_libraries(${target} PRIVATE qdmi::${qdmi_version})
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_compile_definitions(
      ${target} PRIVATE MQSS_MULTICORE_SPEC_VERSION="${_spec_version}"
                        MQSS_MULTICORE_HAS_REATTACHMENT=${reattachment})
    set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET default)
  endfunction()
  mqss_add_multicore_device(mqss_test_multicore_device_v1_3_2 v1.3.2 0)
  mqss_add_multicore_device(mqss_test_multicore_device_v1_3_3 v1.3.3 1)
  mqss_add_multicore_device(mqss_test_multicore_device_v1_3_3_no_reattachment
                            v1.3.3 0)

  # The library's end-to-end tests over the real Driver and multicore device.
  # They join mqss_submitter_tests only when the Driver is built.
  target_sources(
    mqss_submitter_tests
    PRIVATE ChildDevicesEndToEndTest.cpp JobPlacementEndToEndTest.cpp
            ProbePlacementTest.cpp)
  target_compile_definitions(
    mqss_submitter_tests
    PRIVATE
      MQSS_TEST_E2E_DRIVER_PATH="$<TARGET_FILE:mqss_qdmi_driver_v1_3_3>"
      MQSS_TEST_E2E_MULTICORE_PATH="$<TARGET_FILE:mqss_test_multicore_device_v1_3_3>"
      MQSS_TEST_E2E_MULTICORE_V1_3_2_PATH="$<TARGET_FILE:mqss_test_multicore_device_v1_3_2>"
  )
  add_dependencies(
    mqss_submitter_tests mqss_qdmi_driver_v1_3_3
    mqss_test_multicore_device_v1_3_3 mqss_test_multicore_device_v1_3_2)
  add_subdirectory(driver)
endif()
