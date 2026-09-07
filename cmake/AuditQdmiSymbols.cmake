# Copyright (c) 2026 MQSS Maintainers All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Gate 2 (invoked by QdmiShims.cmake as a POST_BUILD step on submitter): no
# instantiation may reference a QDMI C symbol directly. QDMI's client.h declares
# its entry points extern "C", so they keep their unmangled linkage name
# whatever namespace encloses them (Fact 14) -- two instantiations declaring,
# say, QDMI_job_get_results with different arities is ill-formed-NDR under
# [dcl.link]/6. That is harmless exactly as long as no prototype is ever
# ODR-used: every call must go through a dlsym'd function pointer in
# QdmiDispatch. An undefined QDMI_* symbol in the built library means someone
# called an entry point directly instead, and the latent conflict became real.

if(NOT DEFINED LIBRARY)
  message(FATAL_ERROR "AuditQdmiSymbols.cmake requires -DLIBRARY=...")
endif()

find_program(MQSS_NM_EXECUTABLE nm)
if(NOT MQSS_NM_EXECUTABLE)
  message(FATAL_ERROR "AuditQdmiSymbols.cmake requires 'nm' on PATH")
endif()

execute_process(
  COMMAND ${MQSS_NM_EXECUTABLE} -u "${LIBRARY}"
  OUTPUT_VARIABLE undefined_symbols
  RESULT_VARIABLE nm_result
  ERROR_VARIABLE nm_error)

if(NOT nm_result EQUAL 0)
  message(FATAL_ERROR "nm -u failed on ${LIBRARY}: ${nm_error}")
endif()

string(REPLACE "\n" ";" undefined_lines "${undefined_symbols}")

set(bad_symbols "")
foreach(line IN LISTS undefined_lines)
  string(REGEX MATCH "QDMI_[A-Za-z0-9_]*" match "${line}")
  if(match)
    list(APPEND bad_symbols "${match}")
  endif()
endforeach()

if(bad_symbols)
  list(REMOVE_DUPLICATES bad_symbols)
  string(JOIN ", " bad_symbol_list ${bad_symbols})
  message(
    FATAL_ERROR
      "ODR-used QDMI C symbol(s) undefined in ${LIBRARY}: ${bad_symbol_list}. "
      "Every QDMI entry point must be called through a dlsym'd pointer "
      "(QdmiDispatch), never referenced directly.")
endif()

message(STATUS "QDMI symbol audit: no ODR-used QDMI C symbols in ${LIBRARY}")
