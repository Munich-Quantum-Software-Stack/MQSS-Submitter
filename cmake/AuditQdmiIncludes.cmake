# Copyright (c) 2026 MQSS Maintainers All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Gate 1 (invoked by QdmiShims.cmake as the qdmi_shim_include_audit target): no
# QDMI header may be included at global scope in any translation unit. Every
# `#include <qdmi/...>` must sit between MQSS_SHIM_QDMI_BEGIN and
# MQSS_SHIM_QDMI_END (see src/shim/ShimNamespace.h and Fact 14) -- a stray
# global include silently reintroduces a second, ODR-violating definition of
# types like ::QDMI_PROGRAM_FORMAT that neither the compiler nor the linker
# diagnoses. This script makes that invariant a hard configure-time failure
# instead of something only caught by luck at review time.

if(NOT DEFINED SOURCE_DIR)
  message(FATAL_ERROR "AuditQdmiIncludes.cmake requires -DSOURCE_DIR=...")
endif()

# Globbed per directory, each with its own floor check, rather than one combined
# glob. A directory rename, an extension change, or a typo'd path would
# otherwise make the glob match zero files and this audit would print "0 files
# clean" and exit success -- exactly the vacuous pass the invariant this gate
# protects would otherwise be worse than no gate at all. Do not collapse this
# back into a single file(GLOB_RECURSE ...) call without keeping an equivalent
# per-directory floor.
file(GLOB_RECURSE qdmi_dir_files "${SOURCE_DIR}/src/qdmi/*.cpp"
     "${SOURCE_DIR}/src/qdmi/*.hpp" "${SOURCE_DIR}/src/qdmi/*.h")
list(LENGTH qdmi_dir_files qdmi_dir_file_count)
if(qdmi_dir_file_count LESS 1)
  message(
    FATAL_ERROR
      "AuditQdmiIncludes.cmake found no files under ${SOURCE_DIR}/src/qdmi -- "
      "this would make the audit below pass vacuously. Check that the "
      "directory exists and still holds the vendored wrapper sources.")
endif()

file(GLOB_RECURSE shim_dir_files "${SOURCE_DIR}/src/shim/*.cpp"
     "${SOURCE_DIR}/src/shim/*.hpp" "${SOURCE_DIR}/src/shim/*.h")
list(LENGTH shim_dir_files shim_dir_file_count)
if(shim_dir_file_count LESS 1)
  message(
    FATAL_ERROR
      "AuditQdmiIncludes.cmake found no files under ${SOURCE_DIR}/src/shim -- "
      "this would make the audit below pass vacuously. Check that the "
      "directory exists and still holds the shim sources.")
endif()

set(audited_files ${qdmi_dir_files} ${shim_dir_files})

set(violations "")

foreach(source_file IN LISTS audited_files)
  file(STRINGS "${source_file}" lines)
  set(inside_qdmi_block FALSE)
  set(line_number 0)
  foreach(line IN LISTS lines)
    math(EXPR line_number "${line_number} + 1")
    # Anchored to a bare macro-invocation line (only leading/trailing whitespace
    # allowed) so that prose mentioning the macro name -- a doc comment, or the
    # #define lines in ShimNamespace.h itself -- cannot open or close a fake
    # block and mask a genuine stray #include <qdmi/...> until the next real
    # MQSS_SHIM_QDMI_END.
    if(line MATCHES "^[ \t]*MQSS_SHIM_QDMI_BEGIN[ \t]*$")
      set(inside_qdmi_block TRUE)
    elseif(line MATCHES "^[ \t]*MQSS_SHIM_QDMI_END[ \t]*$")
      set(inside_qdmi_block FALSE)
    elseif(line MATCHES "^[ \t]*#[ \t]*include[ \t]*<qdmi/")
      if(NOT inside_qdmi_block)
        list(APPEND violations "${source_file}:${line_number}: ${line}")
      endif()
    endif()
  endforeach()
endforeach()

if(violations)
  string(JOIN "\n  " violation_list ${violations})
  message(
    FATAL_ERROR
      "QDMI header(s) included at global scope -- every #include <qdmi/...> "
      "must sit between MQSS_SHIM_QDMI_BEGIN and MQSS_SHIM_QDMI_END:\n  "
      "${violation_list}")
endif()

list(LENGTH audited_files audited_count)
message(STATUS "QDMI include audit: ${audited_count} files clean")
