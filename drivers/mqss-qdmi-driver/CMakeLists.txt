# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# mqss-qdmi-driver: a QDMI Driver that exposes each configured device library's
# Child Devices as client Devices. One MODULE per Spec Version, each compiled
# only against its own QDMI headers.

include(GNUInstallDirs)

set(MQSS_QDMI_DRIVER_VERSIONS v1.3.2 v1.3.3)
foreach(_qdmi_version IN LISTS MQSS_QDMI_DRIVER_VERSIONS)
  if(NOT _qdmi_version IN_LIST MQSS_SUBMITTER_QDMI_VERSIONS)
    message(
      FATAL_ERROR
        "mqss-qdmi-driver needs QDMI ${_qdmi_version}, which cmake/FetchQDMI.cmake does not fetch"
    )
  endif()
endforeach()

set(MQSS_QDMI_DRIVER_SOURCES
    src/qdmi_driver.cpp
    src/Batch.cpp
    src/Config.cpp
    src/DeviceLibrary.cpp
    src/DriverState.cpp
    src/Jobs.cpp
    src/Loader.cpp
    src/Session.cpp
    src/TestHooks.cpp)

# Adds one Driver MODULE for `qdmi_version`. With `test_hooks`, it is the
# test-only build: same sources, plus the loader log, the allocation
# checkpoints, and the reset hook (see src/TestHooks.h).
function(mqss_add_qdmi_driver target qdmi_version test_hooks)
  string(REGEX REPLACE "^v" "" _spec_version "${qdmi_version}")
  if(_spec_version VERSION_GREATER_EQUAL 1.3.3)
    set(_reattachment 1)
  else()
    set(_reattachment 0)
  endif()
  add_library(${target} MODULE ${MQSS_QDMI_DRIVER_SOURCES})
  target_link_libraries(${target} PRIVATE qdmi::${qdmi_version}
                                          ${CMAKE_DL_LIBS})
  target_compile_features(${target} PRIVATE cxx_std_23)
  target_compile_definitions(
    ${target}
    PRIVATE
      MQSS_QDMI_DRIVER_SPEC_VERSION_STRING="${_spec_version}"
      MQSS_QDMI_DRIVER_HAS_REATTACHMENT=${_reattachment}
      MQSS_QDMI_DRIVER_DEFAULT_CONFIG="${CMAKE_INSTALL_FULL_SYSCONFDIR}/mqss-qdmi-driver/qdmi.conf"
  )
  if(test_hooks)
    target_compile_definitions(${target} PRIVATE MQSS_QDMI_DRIVER_TEST_HOOKS)
  endif()
  # Hidden by default; src/Qdmi.h and src/TestHooks.h mark the exports.
  set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden
                                             VISIBILITY_INLINES_HIDDEN ON)
endfunction()

foreach(_qdmi_version IN LISTS MQSS_QDMI_DRIVER_VERSIONS)
  string(REGEX REPLACE "^v" "" _spec_version "${_qdmi_version}")
  string(REPLACE "." "_" _id "${_spec_version}")
  mqss_add_qdmi_driver(mqss_qdmi_driver_v${_id} ${_qdmi_version} OFF)
  add_library(mqss::qdmi_driver_v${_id} ALIAS mqss_qdmi_driver_v${_id})
  if(MQSS_SUBMITTER_BUILD_TESTS)
    mqss_add_qdmi_driver(mqss_qdmi_driver_v${_id}_test_hooks ${_qdmi_version}
                         ON)
  endif()
endforeach()

# Install only the production binaries, in their own export set and the `driver`
# component, plus a commented example config. A real qdmi.conf is never
# installed, and neither is a test-hooks build.
foreach(_qdmi_version IN LISTS MQSS_QDMI_DRIVER_VERSIONS)
  string(REGEX REPLACE "^v" "" _spec_version "${_qdmi_version}")
  string(REPLACE "." "_" _id "${_spec_version}")
  # Imported as mqss::qdmi_driver_v<id>, matching the in-tree ALIAS.
  set_target_properties(mqss_qdmi_driver_v${_id} PROPERTIES EXPORT_NAME
                                                            qdmi_driver_v${_id})
  install(
    TARGETS mqss_qdmi_driver_v${_id}
    EXPORT mqss-submitter-driverTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/mqss-qdmi-driver
            COMPONENT driver)
endforeach()

install(
  FILES qdmi.conf.example
  DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/mqss-qdmi-driver
  COMPONENT driver)

install(
  EXPORT mqss-submitter-driverTargets
  FILE mqss-submitter-driverTargets.cmake
  NAMESPACE mqss::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mqss-submitter
  COMPONENT driver)
