# Copyright (c) 2026 MQSS Maintainers All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Seven real QDMI driver/device pairs, one per supported version, for the test
# suite. Real drivers rather than hand-written fakes because a fake would encode
# whatever this implementation believes, which is exactly the thing under test.
#
# ExternalProject rather than FetchContent because each of these is a whole
# separate CMake project configured with its own compiler settings, and adding
# seven of them to this build would collide on every target name.
#
# QDMI_REPOSITORY comes from cmake/DependenciesVersion.cmake and is a CACHE
# variable precisely so it is readable from this scope.
include(ExternalProject)

# PROJECT_BINARY_DIR, not CMAKE_BINARY_DIR: this file is included from
# tests/CMakeLists.txt, and CMAKE_BINARY_DIR always names the OUTERMOST build
# directory of whatever configure is running -- QRM&CI's own build/ when this
# subproject is embedded there. PROJECT_BINARY_DIR is this project's
# (MQSSSubmitter's) own binary dir in either case, so the fixture tree lands in
# the same relative place whether this directory is built standalone or as part
# of a parent build.
set(MQSS_SUBMITTER_QDMI_DRIVER_DIR
    "${PROJECT_BINARY_DIR}/qdmi-test-drivers"
    CACHE INTERNAL "Root of the per-version QDMI driver/device fixtures")

set(MQSS_SUBMITTER_QDMI_DRIVER_TARGETS "")

foreach(entry IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "|" ";" parts "${entry}")
  list(GET parts 0 version)
  list(GET parts 1 ref)
  list(GET parts 2 device_target)
  string(REPLACE "." "_" mangled "${version}")

  set(stage "${MQSS_SUBMITTER_QDMI_DRIVER_DIR}/${version}")
  list(APPEND MQSS_SUBMITTER_QDMI_STAGE_DIR_LIST "${stage}")

  # The device library's file name follows its target name, which changed at
  # 1.3.0 -- see Fact 11. Everything else about the two layouts is the same from
  # out here.
  set(device_lib "lib${device_target}.so")

  # The driver keeps a per-version logical name so that the NAME selects the
  # version, not the order of LD_LIBRARY_PATH entries, and so that seven
  # libraries do not share one SONAME.
  set(driver_lib "libqdmi_example_driver_${mangled}.so")

  # All seven surviving versions are annotated git tags, so a shallow clone can
  # always check out the ref the remote advertises. (Revision 5 dropped the
  # unreleased QDMI 1.4.0 commit pin, whose bare SHA a shallow clone could not
  # have reached; GIT_SHALLOW was a variable branching on that pin's presence
  # and is now unconditionally TRUE for all seven surviving versions.)
  #
  # EXCLUDE_FROM_ALL: without it, this target -- an ExternalProject_Add target
  # is wired into the default `all` target unless told otherwise -- builds on
  # every configuration that reaches this file, including
  # -DMQSS_SUBMITTER_BUILD_TESTS=OFF and app-only Docker builds, adding an
  # unconditional network fetch and a full QDMI build to work that never asked
  # for it. tests/unit/CMakeLists.txt's `add_dependencies(TestDriverFixture
  # mqss_submitter_qdmi_test_drivers)` still pulls this target in whenever
  # TestDriverFixture itself is built -- EXCLUDE_FROM_ALL only removes it from
  # the *default*, target-less build, not from anything that actually depends on
  # it.
  ExternalProject_Add(
    qdmi_driver_${mangled}
    GIT_REPOSITORY "${QDMI_REPOSITORY}"
    GIT_TAG ${ref}
    GIT_SHALLOW TRUE
    EXCLUDE_FROM_ALL TRUE
    PREFIX "${PROJECT_BINARY_DIR}/qdmi-ext/${mangled}"
    CMAKE_ARGS -DCMAKE_BUILD_TYPE=Release
               -DBUILD_SHARED_LIBS=ON
               -DBUILD_QDMI_EXAMPLES=ON
               -DBUILD_QDMI_TESTS=OFF
               -DBUILD_QDMI_TEMPLATES=OFF
               -DBUILD_QDMI_DOCS=OFF
               -DBUILD_CXX_QDMI_TESTS=OFF
               -DBUILD_CXX_QDMI_DOCS=OFF
               -DCMAKE_CXX_STANDARD=20
               -DCMAKE_CXX_STANDARD_REQUIRED=ON
               -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    # Both halves. The driver alone is not a runnable QDMI setup.
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --parallel 2 --target
                  qdmi_example_driver
    COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --parallel 2 --target
            ${device_target}
    INSTALL_COMMAND
      ${CMAKE_COMMAND} -E make_directory "${stage}"
      # Locate the two artifacts wherever this version's layout put them and
      # copy them into one flat per-version directory, renaming the driver.
    COMMAND
      ${CMAKE_COMMAND} -DBINARY_DIR=<BINARY_DIR> -DSTAGE=${stage}
      -DDRIVER_LIB=${driver_lib} -DDEVICE_LIB=${device_lib} -P
      ${CMAKE_CURRENT_LIST_DIR}/StageQdmiDriver.cmake
    BUILD_BYPRODUCTS "${stage}/${driver_lib}" "${stage}/${device_lib}"
                     "${stage}/qdmi.conf"
    LOG_DOWNLOAD ON
    LOG_CONFIGURE ON
    LOG_BUILD ON)

  list(APPEND MQSS_SUBMITTER_QDMI_DRIVER_TARGETS qdmi_driver_${mangled})
endforeach()

add_custom_target(mqss_submitter_qdmi_test_drivers
                  DEPENDS ${MQSS_SUBMITTER_QDMI_DRIVER_TARGETS})

# Colon-joined so TestDriverLibraryPath/TestDriverProbe can put every version's
# fixture directory on one LD_LIBRARY_PATH: the probe and resolver tests name
# drivers from several versions in one process, unlike DriverFixture.<version>
# below which is scoped to one version's directory per ctest entry.
string(REPLACE ";" ":" MQSS_SUBMITTER_QDMI_ALL_STAGE_DIRS
               "${MQSS_SUBMITTER_QDMI_STAGE_DIR_LIST}")
set(MQSS_SUBMITTER_QDMI_ALL_STAGE_DIRS
    "${MQSS_SUBMITTER_QDMI_ALL_STAGE_DIRS}"
    CACHE INTERNAL "Colon-joined QDMI fixture directories")
