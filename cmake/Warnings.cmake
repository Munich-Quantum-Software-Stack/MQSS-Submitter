# Copyright (c) 2026 MQSS Maintainers All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# This subproject's own warnings policy, independent of QRM&CI's
# cmake/Warnings.cmake. It used to borrow the parent's qrmci_enable_warnings,
# called from root CMakeLists.txt rather than from here, because this file used
# to run at find_package(MQSSSubmitter) time -- before the parent's own
# cmake/Warnings.cmake was included, so qrmci_enable_warnings was not yet bound
# in this scope. Owning the function here removes that ordering constraint
# entirely: this target (and consumers that only fetch or install it, with no
# QRM&CI tree present at all) no longer depends on a parent build's warnings
# machinery to compile under warnings at all.
option(MQSS_SUBMITTER_WARNINGS_AS_ERRORS
       "Treat warnings as errors for MQSSSubmitter-owned targets" OFF)

function(mqss_submitter_enable_warnings target)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic
                                             -Wconversion -Wsign-conversion)
    if(MQSS_SUBMITTER_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  elseif(MSVC)
    target_compile_options(${target} PRIVATE /W4)
    if(MQSS_SUBMITTER_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  endif()
endfunction()
