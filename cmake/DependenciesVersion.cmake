# Copyright (c) 2026 MQSS Maintainers All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# This subproject's own QDMI pin, owned here rather than inherited from a parent
# build's cmake/DependenciesVersion.cmake. Prefixed MQSS_SUBMITTER_ rather than
# QRMCI_: this table is read by FindQDMI.cmake, QdmiShims.cmake,
# QdmiTestDrivers.cmake, and tests/unit/CMakeLists.txt, all of which live under
# this directory and must resolve identically whether this directory is an
# add_subdirectory of QRM&CI or the root of its own repository.

# The QDMI versions this build carries a client shim for. Each entry is
# "<identity>|<git ref>|<example device target>".
#
# The identity is the QDMI *client ABI* version, which matches every supported
# release's own project(VERSION) exactly -- unlike the now-dropped QDMI 1.4.0,
# whose branch reported a different project version than its ABI.
#
# The device target differs because the example device was renamed and
# restructured at 1.3.0 -- see docs/qdmi-versions.md. A fixture that assumes
# cxx-qdmi-device builds nothing for the first three versions.
#
# The supported floor is 1.2.0. QDMI 1.1.x is deliberately absent: it changed
# QDMI_job_wait's arity, had no QDMI_job_query_property, and numbered the job
# status enumerators differently. Do not add a 1.1 row without reworking the
# per-version shim -- see the wrapper's own Fact 2.
set(MQSS_SUBMITTER_QDMI_VERSIONS
    "1.2.0|v1.2.0|cxx_device"
    "1.2.1|v1.2.1|cxx_device"
    "1.2.2|v1.2.2|cxx_device"
    "1.3.0|v1.3.0|cxx-qdmi-device"
    "1.3.1|v1.3.1|cxx-qdmi-device"
    "1.3.2|v1.3.2|cxx-qdmi-device"
    "1.3.3|v1.3.3|cxx-qdmi-device"
    CACHE STRING "QDMI versions to build client shims for")

# The version whose full CMake project is added to this build, providing
# qdmi::qdmi and the default example driver. Must be one of the identities
# above. The other six are fetched for their headers only.
set(MQSS_SUBMITTER_QDMI_PRIMARY_VERSION
    "1.3.3"
    CACHE STRING "QDMI version providing the qdmi::qdmi target")

# Where every version -- shim header set and ExternalProject fixture alike -- is
# fetched from.
#
# A CACHE variable rather than a plain set() on purpose. QdmiTestDrivers.cmake
# runs in a different directory scope and reads it; a directory-scoped set()
# would expand to empty there, silently producing an ExternalProject with no
# GIT_REPOSITORY.
set(QDMI_REPOSITORY
    "https://github.com/Munich-Quantum-Software-Stack/QDMI.git"
    CACHE STRING "Upstream QDMI repository for shims and test fixtures")

# Kept for the primary's own assertion, which reads the version back out of the
# populated source. Derived from the table so there is still one source of
# truth.
#
# CACHE INTERNAL, not CACHE STRING: this value is derived, never user-set. A
# CACHE STRING sits in ccmake next to the other *_GIT_TAG variables and looks
# editable, but every configure would silently overwrite whatever someone passed
# on the command line with -DMQSS_SUBMITTER_QDMI_GIT_TAG=..., which is worse
# than not exposing it at all. INTERNAL says plainly that this is derived-only,
# and it implies FORCE, so an explicit FORCE is not needed here either.
#
# _qdmi_primary_found guards against a typo'd or stale
# MQSS_SUBMITTER_QDMI_PRIMARY_VERSION. Without it, a value that matches no row
# in the table above leaves MQSS_SUBMITTER_QDMI_GIT_TAG unset on a fresh cache
# -- or silently stale from whatever the previous configure last set it to.
# Either way, FetchContent_Declare(qdmi ... GIT_TAG
# ${MQSS_SUBMITTER_QDMI_GIT_TAG}) then clones QDMI's default branch instead of a
# pinned tag, and the version-mismatch assertion in FindQDMI.cmake cannot catch
# it: an empty or otherwise non-"vX.Y.Z" tag fails that assertion's own regex,
# so it takes the "pinned to non-release revision, skipping the exact version
# assertion" branch and reports success. That is exactly the
# unpinned-and-unnoticed failure mode this whole multi-version scheme exists to
# prevent, so it is checked here instead.
set(_qdmi_primary_found FALSE)
set(_qdmi_identities "")
foreach(_entry IN LISTS MQSS_SUBMITTER_QDMI_VERSIONS)
  string(REPLACE "|" ";" _parts "${_entry}")
  list(GET _parts 0 _identity)
  list(GET _parts 1 _ref)
  list(APPEND _qdmi_identities "${_identity}")
  if(_identity STREQUAL MQSS_SUBMITTER_QDMI_PRIMARY_VERSION)
    set(MQSS_SUBMITTER_QDMI_GIT_TAG
        "${_ref}"
        CACHE INTERNAL "Git ref for the primary QDMI dependency")
    set(_qdmi_primary_found TRUE)
  endif()
endforeach()
if(NOT _qdmi_primary_found)
  string(JOIN ", " _qdmi_identities ${_qdmi_identities})
  message(
    FATAL_ERROR
      "MQSS_SUBMITTER_QDMI_PRIMARY_VERSION is set to "
      "'${MQSS_SUBMITTER_QDMI_PRIMARY_VERSION}', which matches none of the "
      "identities in MQSS_SUBMITTER_QDMI_VERSIONS. Valid identities are: "
      "${_qdmi_identities}. "
      "Leaving this unguarded would leave MQSS_SUBMITTER_QDMI_GIT_TAG unset "
      "(on a fresh cache) or silently stale (from a previous configure); "
      "either way FetchContent_Declare(qdmi ...) in FindQDMI.cmake would "
      "clone QDMI's default branch instead of a pinned tag, and the "
      "version-mismatch assertion there cannot catch this because a "
      "non-'vX.Y.Z' tag takes its 'pinned to non-release revision' branch and "
      "skips the check. Fix the typo, or add a new row to "
      "MQSS_SUBMITTER_QDMI_VERSIONS if this is meant to be a genuinely new "
      "primary version.")
endif()
