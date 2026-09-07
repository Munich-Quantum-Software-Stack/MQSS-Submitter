#!/usr/bin/env bash
# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

set -euo pipefail
build=${1:?usage: run.sh <mqss-submitter-build-dir>}
prefix=$(mktemp -d)
consumer_build=$(mktemp -d)

cmake --install "${build}" --prefix "${prefix}"

# Assert the seam survived the install before trying to use it.
if find "${prefix}/include" -name 'qdmi*' -o -name 'qdmi.hpp' | grep -q .; then
  echo "FAIL: a QDMI header was installed into the public interface" >&2
  exit 1
fi

# And that no QDMI target leaked into the exported link interface. Checked
# against the generated Targets files (no author comments to false-positive
# on) and against MQSSSubmitterConfig.cmake with comment lines stripped first:
# that file's own comments explain, in prose, why there is no QDMI dependency,
# so a blanket text search would fail on the explanation itself.
#
# MQSS_SUBMITTER_QDMI_VERSION is excluded on purpose: it is the exported
# target property (root CMakeLists.txt's EXPORT_PROPERTIES) carrying the
# build's QDMI version as a plain string, e.g. "1.3.3" -- not a QDMI target,
# header, or link dependency. That is exactly the mechanism that lets QRM&CI
# read the same version from a build-tree target and an installed, imported
# one without the install ever naming a real QDMI dependency.
if grep -vi "MQSS_SUBMITTER_QDMI_VERSION" \
     "${prefix}/lib/cmake/MQSSSubmitter/"MQSSSubmitterTargets*.cmake \
   | grep -qi "qdmi"; then
  echo "FAIL: the installed targets file mentions QDMI" >&2
  exit 1
fi
if grep -v '^[[:space:]]*#' \
     "${prefix}/lib/cmake/MQSSSubmitter/MQSSSubmitterConfig.cmake" \
   | grep -qi "qdmi"; then
  echo "FAIL: the installed package config references QDMI outside a comment" >&2
  exit 1
fi

# Configure the consumer in an environment with NO QDMI whatsoever: the prefix
# above is the only thing on CMAKE_PREFIX_PATH, and this build tree (which does
# contain a QDMI checkout) is deliberately not reachable from it. If
# find_package(MQSSSubmitter CONFIG REQUIRED) still needs QDMI, it fails here
# -- which is the whole point of running this out of tree.
env -u CMAKE_PREFIX_PATH -u QDMI_DIR -u qdmi_DIR -u QDMI_ROOT \
  cmake -S "$(dirname "$0")" -B "${consumer_build}" \
        -DCMAKE_PREFIX_PATH="${prefix}" \
        -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF \
        -DCMAKE_BUILD_TYPE=Release
cmake --build "${consumer_build}" --parallel 2
LD_LIBRARY_PATH="${prefix}/lib:${LD_LIBRARY_PATH:-}" "${consumer_build}/consumer"
echo "consumer OK"
