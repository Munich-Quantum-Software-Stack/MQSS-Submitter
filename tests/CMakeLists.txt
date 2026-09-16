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
  DevicePropertiesTest.cpp
  DriverImplTest.cpp
  DriverLifecycleTest.cpp
  ErrorTest.cpp
  HandlesTest.cpp
  JobLifecycleTest.cpp
  ProbeIntegrationTest.cpp
  ProbeOptionsTest.cpp
  ProbePayloadsTest.cpp
  ProbeReportTest.cpp
  ReattachmentAndBatchJobsTest.cpp
  ResultsTest.cpp
  ScaledValueTest.cpp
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

# Builds the real, vendored QDMI v1.3.3 example Driver/Device as real shared
# libraries for the happy-path tests, and generates generated/FixturePaths.h
# with both fixtures' build-time paths.
include(FetchQDMIExampleDriverFixture)
target_include_directories(mqss_submitter_tests
                           PRIVATE ${MQSS_SUBMITTER_GENERATED_DIR})
add_dependencies(mqss_submitter_tests
                 ${MQSS_SUBMITTER_FIXTURE_DEPENDENCY_TARGETS})

include(GoogleTest)
gtest_discover_tests(mqss_submitter_tests)

# Exhaustiveness check: each src/internal/adapters/AdapterDescriptor_*.cpp
# static_asserts its version's real header against the recorded enumerator
# values and _MAX sentinels above -- building `mqss_submitter` (which `check`
# already depends on) exercises all of them; no separate target needed.

# Frozen bootstrap subset assumes 5 function signatures are identical across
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

# Core mechanism: an entry gated to a Spec Version band the active filter isn't
# compiled under must be genuinely unnameable, not merely unused. Proven
# generically here with fake versions, at configure time, before build real
# per-version mapping tables on the same pattern.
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
