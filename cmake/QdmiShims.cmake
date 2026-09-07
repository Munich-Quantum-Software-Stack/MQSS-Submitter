# Copyright (c) 2026 MQSS Maintainers All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# One set of sources, seven compilations. Each instantiation sees exactly one
# QDMI header set and lives in its own namespace, which is what stops seven
# same-named enum types -- and seven copies of the wrapper's global-scope
# declarations -- from colliding at link time.
#
# The wrapper sources are in this list on purpose. They were removed from
# submitter's own source list in Task 5: compiled once, they would bake in one
# ABI, and while nothing currently changes shape across the supported range
# (Fact 2), a future QDMI release could reintroduce exactly that risk.
#
# IsolationProbe.cpp is here too, for every instantiation, not just submitter's
# own consumption. It exports one diagnostic free function per version
# (v<mangled>FormatMax()) so TestWrapperIsolation.cpp -- a QDMI-free test -- can
# prove two instantiations coexist in one link and genuinely disagree about the
# identically-spelled QDMI_PROGRAM_FORMAT_MAX. It adds no behaviour ShimVtable
# exposes and is not part of the vtable body Task 7 fills in.
set(QDMI_SHIM_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi/qdmi_device.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi/qdmi_job.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi/qdmi_lib.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi/qdmi_operation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi/qdmi_session.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi/qdmi_site.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi/qdmi_status.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shim/QdmiShim.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shim/IsolationProbe.cpp)

set(QDMI_SHIM_TARGETS "")
set(QDMI_SHIM_DECLARATIONS "")
set(QDMI_SHIM_ENTRIES "")

# Loop variables are prefixed shim_* rather than the bare entry/parts/version/
# mangled the brief's own snippet uses. cmake/FindQDMI.cmake -- included
# immediately before this file, in the same directory scope -- leaks exactly
# those unprefixed names via its own two foreach(entry IN LISTS
# MQSS_SUBMITTER_QDMI_VERSIONS) loops; reusing them here would silently read or
# clobber FindQDMI.cmake's loop state instead of failing loudly.
foreach(shim_entry IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "|" ";" shim_parts "${shim_entry}")
  list(GET shim_parts 0 shim_version)
  string(REPLACE "." "_" shim_mangled "${shim_version}")
  string(REPLACE "." ";" shim_components "${shim_version}")
  list(GET shim_components 0 shim_major)
  list(GET shim_components 1 shim_minor)
  list(GET shim_components 2 shim_patch)

  add_library(mqss_submitter_shim_${shim_mangled} OBJECT ${QDMI_SHIM_SOURCES})

  # This version's headers come FIRST and are the only QDMI headers this target
  # can see. src/qdmi is on the path because the wrapper's own sources include
  # "qdmi_lib.hpp" unqualified.
  target_include_directories(
    mqss_submitter_shim_${shim_mangled}
    PRIVATE ${QDMI_${shim_mangled}_INCLUDE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/src/qdmi)

  target_compile_definitions(
    mqss_submitter_shim_${shim_mangled}
    PRIVATE MQSS_QDMI_NS=v${shim_mangled} QDMI_SHIM_VERSION_MAJOR=${shim_major}
            QDMI_SHIM_VERSION_MINOR=${shim_minor}
            QDMI_SHIM_VERSION_PATCH=${shim_patch})

  set_target_properties(mqss_submitter_shim_${shim_mangled}
                        PROPERTIES POSITION_INDEPENDENT_CODE ON)

  # Same warnings gate as submitter itself (cmake/Warnings.cmake), applied here
  # rather than from the parent QRM&CI build: this file, like the rest of the
  # subproject, no longer depends on a QRM&CI tree existing at all.
  mqss_submitter_enable_warnings(mqss_submitter_shim_${shim_mangled})

  list(APPEND QDMI_SHIM_TARGETS mqss_submitter_shim_${shim_mangled})
  # Fully-qualified on purpose. ShimRegistry.cpp is NOT a versioned TU, so
  # unlike the shim sources it must spell the version namespace out. This is the
  # one place `shim::v<mangled>::` is correct; inside a versioned TU it would
  # name the parent namespace. See the note in ShimTraits.h.
  string(APPEND QDMI_SHIM_DECLARATIONS
         "namespace shim::v${shim_mangled} { const ShimVtable *vtable(); }\n")
  string(APPEND QDMI_SHIM_ENTRIES "    shim::v${shim_mangled}::vtable,\n")
endforeach()

list(LENGTH MQSS_SUBMITTER_QDMI_VERSIONS QDMI_SHIM_COUNT)

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/src/shim/ShimRegistry.cpp.in
               ${CMAKE_CURRENT_BINARY_DIR}/ShimRegistry.cpp @ONLY)

# Gate 1: no QDMI header may be included at global scope.
#
# The per-version namespace is only an ODR firewall if EVERY QDMI include sits
# inside MQSS_SHIM_QDMI_BEGIN/END (Fact 14). One stray global include
# reintroduces a second definition of ::QDMI_PROGRAM_FORMAT and nothing
# diagnoses it, so this is checked rather than trusted.
add_custom_target(
  qdmi_shim_include_audit ALL
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR} -P
          ${CMAKE_CURRENT_SOURCE_DIR}/cmake/AuditQdmiIncludes.cmake
  COMMENT "Auditing that no QDMI header is included at global scope")
add_dependencies(submitter qdmi_shim_include_audit)

# Gate 2: no instantiation may reference a QDMI C symbol.
#
# extern "C" declarations keep unmangled linkage names whatever namespace
# encloses them, so two instantiations declaring QDMI_job_get_results with
# different arities is ill-formed-NDR under [dcl.link]/6 (Fact 14). That is
# harmless ONLY while no prototype is ever ODR-used -- every call must go
# through a dlsym'd pointer in QdmiDispatch. An undefined QDMI_* symbol here
# means someone called an entry point directly and the conflict became real.
add_custom_command(
  TARGET submitter
  POST_BUILD
  COMMAND ${CMAKE_COMMAND} -DLIBRARY=$<TARGET_FILE:submitter> -P
          ${CMAKE_CURRENT_SOURCE_DIR}/cmake/AuditQdmiSymbols.cmake
  COMMENT "Checking no QDMI C symbol is ODR-used by any shim")
