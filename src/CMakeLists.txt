# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

add_library(
  mqss_submitter
  Client.cpp
  Device.cpp
  Driver.cpp
  internal/AdapterDescriptorGolden.cpp
  internal/adapters/AdapterPlaceholder.cpp
  internal/Bootstrap.cpp
  internal/ChildDiscovery.cpp
  internal/DeviceProperties.cpp
  internal/DriverImpl.cpp
  internal/JobPlacement.cpp
  internal/PayloadFormat.cpp
  internal/SupportedAdapters.cpp
  Job.cpp
  Operation.cpp
  Placement.cpp
  Site.cpp)
# ALIAS mirrors the installed, exported target name (see cmake/install.cmake's
# EXPORT_NAME) so in-tree and installed consumers spell the same name.
add_library(mqss::submitter ALIAS mqss_submitter)
# PUBLIC: an installed static archive can't satisfy its own dlopen/dlclose
# symbols, so a consumer linking the exported target needs -ldl too.
target_link_libraries(mqss_submitter PUBLIC ${CMAKE_DL_LIBS})
# Device.h's public surface reuses `mqss.protocol.v1` enums (`BackendStatus`,
# `CircuitFormat`), so every consumer of this interface needs that generated
# header too.
target_link_libraries(mqss_submitter PUBLIC mqss::mqss)
target_include_directories(
  mqss_submitter PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
                        $<INSTALL_INTERFACE:include>)
target_compile_features(mqss_submitter PUBLIC cxx_std_23)

# Internal headers (src/internal/) are never part of this interface: they are
# added directly to whichever translation unit needs them, never installed. This
# PRIVATE include root lets any file compiled into `mqss_submitter` (and,
# separately, the test binary) say `#include <internal/Foo.h>` without exposing
# `src/` to consumers of the public interface.
target_include_directories(mqss_submitter PRIVATE ${PROJECT_SOURCE_DIR}/src)

# Each per-version Adapter factory gets an isolated OBJECT library linked
# against exactly one QDMI header set to avoid colliding macros and enums.
# Driven by the same list that fetches those header sets, so registering a
# version in cmake/FetchQDMI.cmake is the only CMake change its Adapter needs.
foreach(_qdmi_version IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REGEX REPLACE "^v([0-9]+)\\.([0-9]+)\\.([0-9]+)$" "\\1_\\2_\\3"
                       _adapter_version_id "${_qdmi_version}")
  set(_adapter_target "mqss_adapter_descriptor_${_adapter_version_id}")
  add_library(${_adapter_target} OBJECT
              internal/adapters/AdapterDescriptor_${_adapter_version_id}.cpp)
  target_link_libraries(${_adapter_target} PRIVATE qdmi::${_qdmi_version})
  target_include_directories(
    ${_adapter_target} PRIVATE ${PROJECT_SOURCE_DIR}/src
                               ${PROJECT_SOURCE_DIR}/include)
  target_compile_features(${_adapter_target} PRIVATE cxx_std_23)
  # Embed the objects directly: linking a non-exported OBJECT target would leave
  # a dangling target reference in mqss_submitter's installed export.
  target_sources(mqss_submitter PRIVATE $<TARGET_OBJECTS:${_adapter_target}>)
endforeach()
