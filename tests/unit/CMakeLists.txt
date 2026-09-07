# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

set(MQSS_SUBMITTER_TEST_TARGETS
    TestQdmiEnumMapping TestShimBatchJobGating TestVersionRegistry
    TestWrapperIsolation TestDriverLibraryPath TestDriverProbe)

foreach(target IN LISTS MQSS_SUBMITTER_TEST_TARGETS)
  add_executable(${target} ${target}.cpp)

  target_compile_features(${target} PRIVATE cxx_std_23)
  mqss_submitter_enable_warnings(${target})

  target_link_libraries(${target} PRIVATE mqss::submitter GTest::GTest
                                          GTest::Main)

  add_test(NAME ${target} COMMAND ${target})
endforeach()

# TestQdmiEnumMapping tests the translation that lives BELOW the ISubmitter
# seam, so it is the one test that legitimately needs the private src/ include
# path. It needs no driver: the tables are pure functions.
#
# ShimEnumMapping.h is a per-version header now (it names QDMI constants whose
# existence and values depend on the header set), so this test has to pick an
# ABI like any other consumer. The primary is the natural choice: it is what
# clientAbiVersion() reports and what the rest of the non-shim build compiles
# against. TestShimMatrix is what covers the other six.
string(REPLACE "." "_" primary_mangled "${MQSS_SUBMITTER_QDMI_PRIMARY_VERSION}")
string(REPLACE "." ";" primary_parts "${MQSS_SUBMITTER_QDMI_PRIMARY_VERSION}")
list(GET primary_parts 0 primary_major)
list(GET primary_parts 1 primary_minor)
list(GET primary_parts 2 primary_patch)

target_include_directories(
  TestQdmiEnumMapping PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src
                              ${QDMI_${primary_mangled}_INCLUDE_DIR})
target_compile_definitions(
  TestQdmiEnumMapping
  PRIVATE MQSS_QDMI_NS=v${primary_mangled}
          QDMI_SHIM_VERSION_MAJOR=${primary_major}
          QDMI_SHIM_VERSION_MINOR=${primary_minor}
          QDMI_SHIM_VERSION_PATCH=${primary_patch})

# TestShimBatchJobGating covers the FALSE side of `if constexpr
# (kHasBatchJobFormat)`, which nothing else at unit level exercises:
# TestQdmiEnumMapping above compiles shim/ShimEnumMapping.h only against
# MQSS_SUBMITTER_QDMI_PRIMARY_VERSION (1.3.3, where the trait is true), and the
# shims' own build steps only proved the 1.2.0 instantiation COMPILES, never
# checked what it RETURNS. This target recompiles ShimEnumMapping.h a second
# time, pinned to 1.2.0, exactly like TestQdmiEnumMapping is pinned to the
# primary above -- same technique, different version -- to check
# mapCircuitFormat()/toQdmiFormat() directly. supportsFormat() cannot be reached
# that way: it has internal linkage inside QdmiShim.cpp's anonymous namespace,
# reachable only through ShimVtable, so this target additionally links the real
# mqss_submitter_shim_1_2_0 and mqss_submitter_shim_1_3_1 OBJECT libraries
# (cmake/QdmiShims.cmake) -- the same pattern TestWrapperIsolation uses below --
# to drive it through the actual vtable on both sides of the 1.3.1 boundary
# where QDMI_PROGRAM_FORMAT_BATCHJOB was added. It needs no driver.
target_include_directories(
  TestShimBatchJobGating PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src
                                 ${QDMI_1_2_0_INCLUDE_DIR})
target_compile_definitions(
  TestShimBatchJobGating
  PRIVATE MQSS_QDMI_NS=v1_2_0 QDMI_SHIM_VERSION_MAJOR=1
          QDMI_SHIM_VERSION_MINOR=2 QDMI_SHIM_VERSION_PATCH=0)
target_link_libraries(TestShimBatchJobGating PRIVATE mqss_submitter_shim_1_2_0
                                                     mqss_submitter_shim_1_3_1)

# TestVersionRegistry tests VersionRegistry.h/.cpp through the public header now
# (VersionRegistry.h moved to include/mqss/submitter/), so it needs no private
# include path -- linking mqss::submitter is enough. It needs no driver: the
# registry is a QDMI-free table of facts about QDMI versions.

# TestDriverLibraryPath and TestDriverProbe test the QDMI-free resolver and
# probe (DriverLibraryPath.h/DriverProbe.h), which also live below the
# ISubmitter seam under src/. Both need every one of the seven fixtures'
# directories on LD_LIBRARY_PATH at once, since each test binary names drivers
# from several versions in one process; neither needs a QDMI_CONF, because
# neither initialises a driver.
#
# The QRMCI_TEST_DRIVER_STAGE/QRMCI_TEST_DRIVER_ROOT environment variable names
# are read verbatim by TestDriverLibraryPath.cpp via std::getenv(), so they are
# NOT renamed here even though this directory no longer says QRMCI anywhere else
# -- renaming them would require an accompanying source change, which is out of
# scope for this move.
foreach(target IN ITEMS TestDriverLibraryPath TestDriverProbe)
  target_include_directories(${target}
                             PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
  add_dependencies(${target} mqss_submitter_qdmi_test_drivers)
  set_tests_properties(
    ${target}
    PROPERTIES
      ENVIRONMENT
      "QRMCI_TEST_DRIVER_STAGE=${MQSS_SUBMITTER_QDMI_DRIVER_DIR}/1.3.3;QRMCI_TEST_DRIVER_ROOT=${MQSS_SUBMITTER_QDMI_DRIVER_DIR};LD_LIBRARY_PATH=${MQSS_SUBMITTER_QDMI_ALL_STAGE_DIRS}:$ENV{LD_LIBRARY_PATH}"
  )
endforeach()

# TestWrapperIsolation links two of the seven real per-version
# mqss_submitter_shim_<mangled> OBJECT libraries (cmake/QdmiShims.cmake): both
# compile IsolationProbe.cpp too (see the comment on QDMI_SHIM_SOURCES in
# QdmiShims.cmake), so linking two of them proves they coexist in one link
# without colliding, and genuinely disagree about the identically-spelled
# QDMI_PROGRAM_FORMAT_MAX. It needs no driver and no QDMI include path of its
# own: everything it sees comes across as a plain int, from IsolationProbe.cpp.
target_link_libraries(TestWrapperIsolation PRIVATE mqss_submitter_shim_1_3_0
                                                   mqss_submitter_shim_1_3_1)

# TestDriverFixture is built the same way as the targets in
# MQSS_SUBMITTER_TEST_TARGETS above, but is deliberately NOT one of them: every
# one of those gets a bare `add_test(NAME ${target} COMMAND ${target})` with no
# environment, and this binary's gtest cases all require QRMCI_TEST_DRIVER_NAME
# and a qdmi.conf in the working directory to do anything but fail. The only
# ctest entries for this binary are the seven per-version ones registered below,
# each supplying that environment itself.
add_executable(TestDriverFixture TestDriverFixture.cpp)
target_compile_features(TestDriverFixture PRIVATE cxx_std_23)
mqss_submitter_enable_warnings(TestDriverFixture)
target_link_libraries(TestDriverFixture PRIVATE mqss::submitter GTest::GTest
                                                GTest::Main)

# One ctest entry per version, each its own process. Three reasons, all real: *
# all seven driver libraries carry the SONAME libqdmi_example_driver.so until
# they are renamed, and even renamed, one process holding several QDMI drivers
# at once is not a configuration anyone deploys; * QDMI_CONF is only accepted
# from the process's own working directory; * a crash in one version's driver
# should not take the other seven with it.
foreach(entry IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "|" ";" parts "${entry}")
  list(GET parts 0 version)
  string(REPLACE "." "_" mangled "${version}")
  set(stage "${MQSS_SUBMITTER_QDMI_DRIVER_DIR}/${version}")

  add_test(NAME DriverFixture.${version}
           COMMAND $<TARGET_FILE:TestDriverFixture>)
  set_tests_properties(
    DriverFixture.${version}
    PROPERTIES
      # The conf must be under the process's CWD.
      WORKING_DIRECTORY
      "${stage}"
      ENVIRONMENT
      "QDMI_CONF=${stage}/qdmi.conf;QRMCI_TEST_DRIVER_NAME=qdmi_example_driver_${mangled};LD_LIBRARY_PATH=${stage}:$ENV{LD_LIBRARY_PATH}"
      LABELS
      "qdmi-matrix")
endforeach()

add_dependencies(TestDriverFixture mqss_submitter_qdmi_test_drivers)

# TestShimMatrix is the acceptance test for the whole multi-version shim: it
# drives createSubmitter() through the real shim against the real example driver
# built from the same QDMI version, one process per version, for the same three
# reasons as TestDriverFixture above.
add_executable(TestShimMatrix TestShimMatrix.cpp)
target_compile_features(TestShimMatrix PRIVATE cxx_std_23)
mqss_submitter_enable_warnings(TestShimMatrix)
target_link_libraries(TestShimMatrix PRIVATE mqss::submitter GTest::GTest
                                             GTest::Main)

foreach(entry IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "|" ";" parts "${entry}")
  list(GET parts 0 version)
  string(REPLACE "." "_" mangled "${version}")
  set(stage "${MQSS_SUBMITTER_QDMI_DRIVER_DIR}/${version}")

  add_test(NAME ShimMatrix.${version} COMMAND $<TARGET_FILE:TestShimMatrix>)
  set_tests_properties(
    ShimMatrix.${version}
    PROPERTIES
      # qdmi.conf must sit in this process's own CWD.
      WORKING_DIRECTORY
      "${stage}"
      ENVIRONMENT
      "QDMI_CONF=${stage}/qdmi.conf;QRMCI_TEST_DRIVER_VERSION=${version};LD_LIBRARY_PATH=${stage}:$ENV{LD_LIBRARY_PATH}"
      LABELS
      "qdmi-matrix")
endforeach()

add_dependencies(TestShimMatrix mqss_submitter_qdmi_test_drivers)
