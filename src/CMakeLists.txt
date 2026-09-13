# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

add_library(mqss_submitter INTERFACE)
target_include_directories(
  mqss_submitter INTERFACE $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
                           $<INSTALL_INTERFACE:include>)
target_compile_features(mqss_submitter INTERFACE cxx_std_23)

# Internal headers (src/internal/) are never part of this interface: they are
# added directly to whichever translation unit needs them, never installed.
