# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Fetches the QDMI headers for every supported Spec Version directly from
# https://github.com/Munich-Quantum-Software-Stack/QDMI at build-configure time
#
# Produces one INTERFACE target per version, `qdmi::<version>`, whose include
# path is that version's `include/` directory (so `#include "qdmi/client.h"`
# resolves).

include(FetchContent)

set(MQSS_SUBMITTER_QDMI_VERSIONS
    v1.2.0
    v1.2.1
    v1.2.2
    v1.3.0
    v1.3.1
    v1.3.2
    v1.3.3)

foreach(_qdmi_version IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "." "_" _qdmi_version_id "${_qdmi_version}")
  set(_qdmi_content_name "qdmi_${_qdmi_version_id}")

  FetchContent_Declare(
    ${_qdmi_content_name}
    GIT_REPOSITORY https://github.com/Munich-Quantum-Software-Stack/QDMI.git
    GIT_TAG ${_qdmi_version}
    GIT_SHALLOW TRUE)

  # Populate only — do not add_subdirectory QDMI's own CMakeLists.txt, this
  # library only needs the headers it ships.
  cmake_policy(PUSH)
  if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
  endif()
  FetchContent_GetProperties(${_qdmi_content_name})
  if(NOT ${_qdmi_content_name}_POPULATED)
    FetchContent_Populate(${_qdmi_content_name})
  endif()
  cmake_policy(POP)

  add_library(${_qdmi_content_name} INTERFACE)
  target_include_directories(
    ${_qdmi_content_name}
    INTERFACE $<BUILD_INTERFACE:${${_qdmi_content_name}_SOURCE_DIR}/include>)
  add_library(qdmi::${_qdmi_version} ALIAS ${_qdmi_content_name})
endforeach()
