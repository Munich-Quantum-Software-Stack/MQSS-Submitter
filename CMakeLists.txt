# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

cmake_minimum_required(VERSION 3.25)
project(
  MQSSSubmitter
  LANGUAGES C CXX
  VERSION 1.0.0
  DESCRIPTION
    "MQSS Submitter Library to submit quantum tasks to a backend using QDMI")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE
      Release
      CACHE STRING "Choose the type of build." FORCE)
endif()

# Own pin, own module path: this directory no longer depends on a parent build's
# cmake/DependenciesVersion.cmake having already run.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/DependenciesVersion.cmake)
include(cmake/FindQDMI.cmake)
include(GNUInstallDirs)

# Own warnings policy, applied to this target and its seven shims below, rather
# than relying on the parent to reach in and apply qrmci_enable_warnings from
# outside (root CMakeLists.txt used to do exactly that, because this file used
# to run before the parent's cmake/Warnings.cmake was included -- see
# mqss_submitter_enable_warnings's own file for why that ordering problem no
# longer applies once this target owns the call itself).
include(cmake/Warnings.cmake)

add_library(
  submitter SHARED
  src/AbiVersion.cpp src/DriverLibraryPath.cpp src/DriverProbe.cpp
  src/QdmiSubmitter.cpp src/VersionRegistry.cpp)
add_library(mqss::submitter ALIAS submitter)

# The vendored wrapper under src/qdmi/ requires a per-version namespace
# (MQSS_QDMI_NS) to compile at all -- see src/shim/ShimNamespace.h -- so it is
# never compiled into submitter's own source list above. QdmiShims.cmake instead
# compiles the wrapper and the shim once per supported QDMI version as OBJECT
# libraries and the generated ShimRegistry.cpp maps AbiVersion to the right one;
# both are added to this target below.
#
# This include is deliberately AFTER add_library(submitter ...) rather than
# immediately after cmake/FindQDMI.cmake: QdmiShims.cmake's isolation gates
# (add_dependencies / add_custom_command TARGET submitter) need the target to
# already exist.
include(cmake/QdmiShims.cmake)

target_sources(submitter PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/ShimRegistry.cpp)
foreach(shim IN LISTS QDMI_SHIM_TARGETS)
  target_sources(submitter PRIVATE $<TARGET_OBJECTS:${shim}>)
endforeach()

# qdmi::qdmi is PRIVATE, and that is load-bearing.
#
# It is an INTERFACE (header-only) target populated by FetchContent and never
# installed, so a PUBLIC dependency would put a target the consumer cannot
# resolve into the exported link interface. It is also unnecessary: the seven
# per-version shim object libraries carry their own QDMI include paths
# (cmake/QdmiShims.cmake), and submitter's own sources compile no QDMI at all.
# The installed interface is ISubmitter.h, which names no QDMI type.
target_link_libraries(submitter PRIVATE qdmi::qdmi ${CMAKE_DL_LIBS}
                                        ${QDMI_SHIM_TARGETS})

# The QDMI version this build compiled against, so clientAbiVersion() reports a
# property of the headers rather than something configurable at runtime.
target_compile_definitions(
  submitter
  PRIVATE MQSS_SUBMITTER_QDMI_VERSION_MAJOR=${MQSS_SUBMITTER_QDMI_VERSION_MAJOR}
          MQSS_SUBMITTER_QDMI_VERSION_MINOR=${MQSS_SUBMITTER_QDMI_VERSION_MINOR}
          MQSS_SUBMITTER_QDMI_VERSION_PATCH=${MQSS_SUBMITTER_QDMI_VERSION_PATCH}
)

# Carried on the target too, not just the CACHE INTERNAL vars above: those are
# directory-scoped-but-cached, which works for a build-tree consumer, but an
# installed, imported mqss::submitter has no cache to read from, and the package
# config file (cmake/MQSSSubmitterConfig.cmake.in) deliberately exports no
# variables of its own. EXPORT_PROPERTIES is what makes this property survive
# into the generated MQSSSubmitterTargets.cmake, so get_target_property(...
# mqss::submitter MQSS_SUBMITTER_QDMI_VERSION) returns the same string whether
# the target came from this build or an installed package.
set_target_properties(
  submitter
  PROPERTIES
    MQSS_SUBMITTER_QDMI_VERSION
    "${MQSS_SUBMITTER_QDMI_VERSION_MAJOR}.${MQSS_SUBMITTER_QDMI_VERSION_MINOR}.${MQSS_SUBMITTER_QDMI_VERSION_PATCH}"
    EXPORT_PROPERTIES MQSS_SUBMITTER_QDMI_VERSION)

# The PUBLIC path differs between building here and consuming an install, so it
# must be a generator expression: an exported target that names a source
# directory is not consumable anywhere else.
#
# src/qdmi stays PRIVATE and stays uninstalled -- that is what makes it
# impossible for a consumer to include qdmi.hpp even by accident. The public
# interface is include/mqss/submitter/, which holds ISubmitter.h and
# VersionRegistry.h and nothing QDMI-typed.
#
# src/ itself stays PRIVATE and is needed so the generated ShimRegistry.cpp
# (built under CMAKE_CURRENT_BINARY_DIR, not src/) can find "ShimVtable.h" by
# its unqualified quote-include.
#
# BUILD_INTERFACE and INSTALL_INTERFACE both name the include root ABOVE mqss/,
# not the mqss/submitter directory itself: every caller, in-tree or installed,
# includes the qualified path <mqss/submitter/ISubmitter.h> (naming the
# mqss/submitter directory directly would instead resolve it as <ISubmitter.h>).
# Both interfaces resolving to the same spelling is what lets QRM&CI switch
# between consuming this build-tree target and an installed mqss::submitter
# package without changing a single #include.
target_include_directories(
  submitter
  PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi)

# Treat this target's own headers as SYSTEM for every consumer, the same
# treatment root CMakeLists.txt used to apply from outside
# (qrmci_treat_as_system, cmake/Warnings.cmake): find_package'd IMPORTED targets
# get this by default, but a FetchContent'd or add_subdirectory'd target does
# not, so a consumer's -Wconversion/-Wpedantic/etc. would otherwise fire on this
# library's headers. Self-applying it here means QRM&CI no longer needs to know
# this target exists to do it -- true in both fetch and installed-package mode.
set_target_properties(submitter PROPERTIES SYSTEM TRUE)

# This target's own sources still compile under warnings, same as any other
# QRM-owned code -- SYSTEM above governs how *consumers* see these headers, not
# how this library's own .cpp files are compiled.
mqss_submitter_enable_warnings(submitter)

# This subproject's own tests, including the seven real driver/device fixtures
# cmake/QdmiTestDrivers.cmake builds for them. Default ON so both a standalone
# configure and an embedding QRM&CI build exercise them; a FetchContent consumer
# that only wants the library sets this OFF and pays for none of it -- no
# ExternalProject driver builds, no GTest dependency.
option(MQSS_SUBMITTER_BUILD_TESTS "Build MQSSSubmitter's own tests" ON)
if(MQSS_SUBMITTER_BUILD_TESTS)
  # Only when this is the top-level project: an embedding build (QRM&CI today)
  # has already called enable_testing() itself, before
  # find_package(MQSSSubmitter) runs -- calling it again here would be harmless
  # but redundant, and a subproject should not assume it owns global
  # test-enablement when it is not the one driving the build.
  if(PROJECT_IS_TOP_LEVEL)
    enable_testing()
  endif()
  add_subdirectory(tests)
endif()

# Install and export rules, ahead of a later extraction to its own repository.
include(CMakePackageConfigHelpers)

# INCLUDES DESTINATION names the include root above mqss/, matching the
# INSTALL_INTERFACE above -- not the mqss/submitter subdirectory the header
# actually installs into (see that comment for why the two must differ).
install(
  TARGETS submitter
  EXPORT MQSSSubmitterTargets
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

# Only ISubmitter.h and VersionRegistry.h are installed. Everything under src/
# -- the seven shims, the vendored wrapper, the probe -- is implementation, and
# installing any of it would put a QDMI-typed header on a consumer's include
# path and undo the seam. VersionRegistry.h is QDMI-free by its own design (see
# its @file comment), which is what makes installing it alongside ISubmitter.h
# safe.
install(FILES include/mqss/submitter/ISubmitter.h
              include/mqss/submitter/VersionRegistry.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mqss/submitter)

install(
  EXPORT MQSSSubmitterTargets
  FILE MQSSSubmitterTargets.cmake
  NAMESPACE mqss::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/MQSSSubmitter)

configure_package_config_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/cmake/MQSSSubmitterConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/MQSSSubmitterConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/MQSSSubmitter)

write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/MQSSSubmitterConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)

# Both generated files must be INSTALLED, not merely generated. Revision 1
# generated the version file and installed neither it nor a config file, so
# find_package(MQSSSubmitter CONFIG) could never succeed.
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/MQSSSubmitterConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/MQSSSubmitterConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/MQSSSubmitter)
