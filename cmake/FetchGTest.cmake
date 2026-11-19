# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Fetches GoogleTest at build-configure time instead of relying on a
# system-installed package, so the test suite builds the same way in every
# environment.

include(FetchContent)

set(MQSS_SUBMITTER_GTEST_VERSION v1.18.0)

set(gtest_force_shared_crt
    ON
    CACHE BOOL "" FORCE)
option(INSTALL_GTEST "" OFF)
option(BUILD_GMOCK "" OFF)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG ${MQSS_SUBMITTER_GTEST_VERSION}
  GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(googletest)
