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
  internal/DeviceProperties.cpp
  internal/DriverImpl.cpp
  internal/PayloadFormat.cpp
  internal/SupportedAdapters.cpp
  Job.cpp
  Operation.cpp
  Site.cpp)
target_link_libraries(mqss_submitter PRIVATE ${CMAKE_DL_LIBS})
# Device.h's public surface reuses `mqss.protocol.v1` enums (`BackendStatus`,
# `CircuitFormat`), so every consumer of this interface needs that generated
# header too.
target_link_libraries(mqss_submitter PUBLIC mqss::mqss)
target_include_directories(
  mqss_submitter PUBLIC $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
                        $<INSTALL_INTERFACE:include>)
target_compile_features(mqss_submitter PUBLIC cxx_std_23)

# Internal headers (src/internal/) are never part of this interface: they are
# added directly to whichever translation unit needs them, never installed. This
# PRIVATE include root lets any file compiled into `mqss_submitter` (and,
# separately, the test binary) say `#include <internal/Foo.h>` without exposing
# `src/` to consumers of the public interface.
target_include_directories(mqss_submitter PRIVATE ${CMAKE_SOURCE_DIR}/src)

# Each per-version Adapter factory that touches a real vendored QDMI header gets
# its own OBJECT library linking exactly one qdmi::<version> target -- never
# combined with another version's headers in one TU, since two versions'
# macros/enums of the same name would otherwise collide.
add_library(mqss_adapter_descriptor_1_3_3 OBJECT
            internal/adapters/AdapterDescriptor_1_3_3.cpp)
target_link_libraries(mqss_adapter_descriptor_1_3_3 PRIVATE qdmi::v1.3.3)
target_include_directories(
  mqss_adapter_descriptor_1_3_3 PRIVATE ${CMAKE_SOURCE_DIR}/src
                                        ${CMAKE_SOURCE_DIR}/include)
target_compile_features(mqss_adapter_descriptor_1_3_3 PRIVATE cxx_std_23)

target_link_libraries(mqss_submitter PRIVATE mqss_adapter_descriptor_1_3_3)

# The 1.2.0/1.2.1/1.2.2/1.3.0 family: one client-facing header set,
# byte-identical across all four tags, so each gets its own isolated object
# library linking that version's own qdmi::<version> target.
foreach(_qdmi_family_version IN ITEMS 1_2_0 1_2_1 1_2_2 1_3_0)
  string(REPLACE "_" "." _qdmi_family_version_dotted "${_qdmi_family_version}")
  add_library(mqss_adapter_descriptor_${_qdmi_family_version} OBJECT
              internal/adapters/AdapterDescriptor_${_qdmi_family_version}.cpp)
  target_link_libraries(mqss_adapter_descriptor_${_qdmi_family_version}
                        PRIVATE qdmi::v${_qdmi_family_version_dotted})
  target_include_directories(
    mqss_adapter_descriptor_${_qdmi_family_version}
    PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/include)
  target_compile_features(mqss_adapter_descriptor_${_qdmi_family_version}
                          PRIVATE cxx_std_23)
  target_link_libraries(mqss_submitter
                        PRIVATE mqss_adapter_descriptor_${_qdmi_family_version})
endforeach()

add_library(mqss_adapter_descriptor_1_3_1 OBJECT
            internal/adapters/AdapterDescriptor_1_3_1.cpp)
target_link_libraries(mqss_adapter_descriptor_1_3_1 PRIVATE qdmi::v1.3.1)
target_include_directories(
  mqss_adapter_descriptor_1_3_1 PRIVATE ${CMAKE_SOURCE_DIR}/src
                                        ${CMAKE_SOURCE_DIR}/include)
target_compile_features(mqss_adapter_descriptor_1_3_1 PRIVATE cxx_std_23)
target_link_libraries(mqss_submitter PRIVATE mqss_adapter_descriptor_1_3_1)

add_library(mqss_adapter_descriptor_1_3_2 OBJECT
            internal/adapters/AdapterDescriptor_1_3_2.cpp)
target_link_libraries(mqss_adapter_descriptor_1_3_2 PRIVATE qdmi::v1.3.2)
target_include_directories(
  mqss_adapter_descriptor_1_3_2 PRIVATE ${CMAKE_SOURCE_DIR}/src
                                        ${CMAKE_SOURCE_DIR}/include)
target_compile_features(mqss_adapter_descriptor_1_3_2 PRIVATE cxx_std_23)
target_link_libraries(mqss_submitter PRIVATE mqss_adapter_descriptor_1_3_2)
