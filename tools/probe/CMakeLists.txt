# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# The probe consumes only include/mqss/submitter/ -- never src/internal/, never
# a QDMI header. That is deliberate: it doubles as a live proof that the public
# interface is self-sufficient for a real client.
add_library(mqss_submitter_probe_lib STATIC
            Payloads.cpp Probe.cpp ProbeOptions.cpp Report.cpp Verdicts.cpp)
target_link_libraries(mqss_submitter_probe_lib PUBLIC mqss_submitter mqss::mqss)
target_include_directories(mqss_submitter_probe_lib
                           PUBLIC ${PROJECT_SOURCE_DIR}/tools)
target_compile_features(mqss_submitter_probe_lib PUBLIC cxx_std_23)

add_executable(mqss-submitter-probe main.cpp)
target_link_libraries(mqss-submitter-probe PRIVATE mqss_submitter_probe_lib)
