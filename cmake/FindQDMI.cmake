# Copyright (c) 2026 MQSS Maintainers All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

include(FetchContent)

FetchContent_Declare(
  qdmi
  GIT_REPOSITORY ${QDMI_REPOSITORY}
  GIT_TAG ${MQSS_SUBMITTER_QDMI_GIT_TAG})

# Declaring qdmi first also means owning how it is built: these options must be
# set before it is populated, and whoever populates it first is the only one
# whose settings take effect. MQSSCI's own Findqdmi.cmake sets exactly this
# block, and it used to be the first declarer; now that the submitter is, the
# same settings have to be made here or QDMI is built without the example driver
# -- which MQSSCIPasses links against and the unit tests run against.
set(BUILD_QDMI_EXAMPLES
    ON
    CACHE BOOL "" FORCE)
set(BUILD_QDMI_TESTS
    OFF
    CACHE BOOL "" FORCE)
set(BUILD_QDMI_TEMPLATES
    OFF
    CACHE BOOL "" FORCE)
set(BUILD_QDMI_DOCS
    OFF
    CACHE BOOL "" FORCE)

# QDMI is built shared, then the previous setting is restored so this does not
# leak into the rest of the build tree. Whether it was *defined* is saved too:
# restoring an undefined variable with set(... CACHE BOOL "") would leave a
# defined-but-empty cache entry behind, which flips the answer to a downstream
# if(DEFINED BUILD_SHARED_LIBS) from false to true.
if(DEFINED BUILD_SHARED_LIBS)
  set(_qdmi_had_shared_libs TRUE)
  set(_qdmi_saved_shared_libs ${BUILD_SHARED_LIBS})
else()
  set(_qdmi_had_shared_libs FALSE)
endif()
set(BUILD_SHARED_LIBS
    ON
    CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(qdmi)
if(_qdmi_had_shared_libs)
  set(BUILD_SHARED_LIBS
      ${_qdmi_saved_shared_libs}
      CACHE BOOL "" FORCE)
else()
  unset(BUILD_SHARED_LIBS CACHE)
endif()

# Assert what actually materialized. FetchContent is first-declaration-wins, so
# if some dependency were declared before this file runs and asked for another
# revision, qdmi-src would silently be that other revision and the submitter
# would compile against headers it did not choose. Read the version out of the
# populated source rather than trusting the tag we asked for.
file(
  STRINGS "${qdmi_SOURCE_DIR}/CMakeLists.txt" _qdmi_version_line
  REGEX "^[ \t]*VERSION[ \t]+[0-9]+\\.[0-9]+\\.[0-9]+[ \t]*$"
  LIMIT_COUNT 1)
if(NOT _qdmi_version_line)
  message(
    FATAL_ERROR
      "Could not read a project version from ${qdmi_SOURCE_DIR}/CMakeLists.txt."
  )
endif()
string(REGEX MATCH "([0-9]+)\\.([0-9]+)\\.([0-9]+)" _qdmi_version
             "${_qdmi_version_line}")
# CACHE INTERNAL rather than a plain set(): this file is included from the
# submitter's own CMakeLists.txt, which the root adds as a subdirectory, so a
# directory-scoped variable would not reach the root -- where Task 10's
# ConfigDefaults substitution needs it.
set(MQSS_SUBMITTER_QDMI_VERSION_MAJOR
    "${CMAKE_MATCH_1}"
    CACHE INTERNAL "QDMI client ABI major version this build compiled against")
set(MQSS_SUBMITTER_QDMI_VERSION_MINOR
    "${CMAKE_MATCH_2}"
    CACHE INTERNAL "QDMI client ABI minor version this build compiled against")
set(MQSS_SUBMITTER_QDMI_VERSION_PATCH
    "${CMAKE_MATCH_3}"
    CACHE INTERNAL "QDMI client ABI patch version this build compiled against")

# Only a vX.Y.Z tag can be compared against the version in the source. Two of
# the pins in cmake/DependenciesVersion.cmake are branch names by design, so a
# branch or SHA pin here is legitimate and must not be reported as a mismatch --
# there is simply nothing to assert against.
if(MQSS_SUBMITTER_QDMI_GIT_TAG MATCHES "^v[0-9]+\\.[0-9]+\\.[0-9]+$")
  if(NOT "v${_qdmi_version}" STREQUAL "${MQSS_SUBMITTER_QDMI_GIT_TAG}")
    message(
      FATAL_ERROR
        "QDMI version mismatch: MQSS_SUBMITTER_QDMI_GIT_TAG requested "
        "'${MQSS_SUBMITTER_QDMI_GIT_TAG}' but the populated source at "
        "${qdmi_SOURCE_DIR} is version ${_qdmi_version}. The usual cause is "
        "that another dependency declared qdmi first -- FetchContent is "
        "first-declaration-wins -- so ensure find_package(MQSSSubmitter) runs "
        "before find_package(MQSSCI) in the root CMakeLists.txt.")
  endif()
else()
  message(
    STATUS
      "QDMI pinned to non-release revision '${MQSS_SUBMITTER_QDMI_GIT_TAG}'; skipping "
      "the exact version assertion.")
endif()

message(STATUS "QDMI ${_qdmi_version} (client ABI "
               "${MQSS_SUBMITTER_QDMI_VERSION_MAJOR}."
               "${MQSS_SUBMITTER_QDMI_VERSION_MINOR})")

# ---------------------------------------------------------------------------
# The six non-primary versions: headers only.
#
# These are fetched but never added to the build. FetchContent_MakeAvailable
# would otherwise run add_subdirectory and every one of them would try to define
# targets named qdmi, qdmi_project_warnings and qdmi_example_driver -- the same
# collision that forbids a second MakeAvailable of the primary.
#
# SOURCE_SUBDIR names a directory that does not exist, so the content is
# downloaded and <name>_SOURCE_DIR is set, but there is no CMakeLists.txt to add
# and no target is created. This replaces the single-argument
# FetchContent_Populate(), which policy CMP0169 deprecated and which must not be
# used: this repo configures under CMake 4.3.
# ---------------------------------------------------------------------------

# QDMI_REPOSITORY comes from cmake/DependenciesVersion.cmake as a cache variable
# -- do not redefine it here.

foreach(entry IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "|" ";" parts "${entry}")
  list(GET parts 0 version)
  list(GET parts 1 ref)
  string(REPLACE "." "_" mangled "${version}")

  if(version STREQUAL MQSS_SUBMITTER_QDMI_PRIMARY_VERSION)
    # Already materialised above, under the shared name `qdmi`. Point the
    # per-version variables at it so the shim loop in QdmiShims.cmake can treat
    # all seven identically.
    set(QDMI_${mangled}_SOURCE_DIR
        "${qdmi_SOURCE_DIR}"
        CACHE INTERNAL "QDMI ${version} source tree")
  else()
    FetchContent_Declare(
      qdmi_${mangled}
      GIT_REPOSITORY ${QDMI_REPOSITORY}
      GIT_TAG ${ref}
      SOURCE_SUBDIR qrmci-headers-only-do-not-add)
    FetchContent_MakeAvailable(qdmi_${mangled})
    set(QDMI_${mangled}_SOURCE_DIR
        "${qdmi_${mangled}_SOURCE_DIR}"
        CACHE INTERNAL "QDMI ${version} source tree")
  endif()

  set(QDMI_${mangled}_INCLUDE_DIR
      "${QDMI_${mangled}_SOURCE_DIR}/include"
      CACHE INTERNAL "QDMI ${version} headers")

  if(NOT EXISTS "${QDMI_${mangled}_INCLUDE_DIR}/qdmi/client.h")
    message(
      FATAL_ERROR
        "QDMI ${version}: no client.h under ${QDMI_${mangled}_INCLUDE_DIR}. "
        "Either the ref '${ref}' is wrong or the SOURCE_SUBDIR guard stopped "
        "the download instead of just the add_subdirectory.")
  endif()
  message(STATUS "QDMI ${version} headers: ${QDMI_${mangled}_INCLUDE_DIR}")
endforeach()

# The standard headers ShimNamespace.h pre-includes at global scope. QDMI's own
# headers may include these and nothing else: anything further would be pulled
# into a shim namespace by the MQSS_SHIM_QDMI_BEGIN wrapping and would declare,
# for example, mqss::submitter::shim::v<mangled>::uint32_t.
#
# If upstream adds an include, the fix is to add it HERE and to the pre-include
# block in ShimNamespace.h, in the same commit. Never silence this by dropping
# the check.
#
# Revision 5: this allowlist briefly carried "stdint.h" for the now-dropped QDMI
# 1.4.0 pin, whose constants.h:29 included it for the program-format struct's
# uint32_t fields. That struct and that pin are gone (see the Revision 5 section
# below); the verified union across the seven surviving versions' headers is
# exactly cstddef and stddef.h. The stdint.h ruling in the ledger is withdrawn
# as moot.
set(QDMI_ALLOWED_SYSTEM_INCLUDES "cstddef" "stddef.h")

# The REGEX below only matches a literal `#include <...>` line. A quoted
# include, a macro-indirected one (`#include HEADER_MACRO`), or one split across
# a backslash continuation would not match and so would silently evade this
# audit. No QDMI header uses any of those forms today (verified across all
# seven), so the regex is left simple rather than hardened against a hazard that
# has not shown up in practice.
foreach(entry IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "|" ";" parts "${entry}")
  list(GET parts 0 version)
  string(REPLACE "." "_" mangled "${version}")

  file(GLOB qdmi_headers "${QDMI_${mangled}_INCLUDE_DIR}/qdmi/*.h")
  foreach(header IN LISTS qdmi_headers)
    file(STRINGS "${header}" include_lines REGEX "^[ \t]*#[ \t]*include[ \t]*<")
    foreach(line IN LISTS include_lines)
      string(REGEX REPLACE "^[ \t]*#[ \t]*include[ \t]*<([^>]+)>.*" "\\1" inc
                           "${line}")
      if(NOT inc IN_LIST QDMI_ALLOWED_SYSTEM_INCLUDES)
        message(
          FATAL_ERROR
            "QDMI ${version}: ${header} includes <${inc}>, which is not in "
            "QDMI_ALLOWED_SYSTEM_INCLUDES. QDMI headers are included inside "
            "the per-version namespace (Fact 14), so every standard header "
            "they reach for must first be pre-included at global scope by "
            "src/shim/ShimNamespace.h. Add <${inc}> to BOTH that header's "
            "pre-include block and this allowlist.")
      endif()
    endforeach()
  endforeach()
endforeach()
list(LENGTH MQSS_SUBMITTER_QDMI_VERSIONS _qdmi_audited_count)
message(
  STATUS "QDMI header include audit: all ${_qdmi_audited_count} sets clean")
