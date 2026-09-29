#!/bin/sh
# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Packaging checks, run against an already-built top-level build tree with the
# Driver and the tests on:
#   1. a full install has the expected layout (check-install-layout.sh);
#   2. a consumer with find_package(... REQUIRED COMPONENTS driver) builds and
#      loads the installed Driver;
#   3. against an install without the `driver` component,
#      OPTIONAL_COMPONENTS driver succeeds with mqss-submitter_driver_FOUND
#      false, and REQUIRED COMPONENTS driver fails;
#   4. an unknown required component fails;
#   5. a `driver`-only install has the binaries and qdmi.conf.example but no
#      library or package, and its binary loads by path.
#
# Usage: tests/package/check-package.sh <build-dir> <scratch-dir>
# <scratch-dir> is deleted and recreated.

set -eu

fail() {
  echo "check-package: $*" >&2
  exit 1
}

[ $# -eq 2 ] || fail "usage: $0 <build-dir> <scratch-dir>"
build=$(cd "$1" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
consumer="$here/consumer"
rm -rf "$2"
mkdir -p "$2"
scratch=$(cd "$2" && pwd)

# 1. Full install.
full="$scratch/full"
cmake --install "$build" --prefix "$full" >/dev/null
sh "$here/check-install-layout.sh" "$full"

# 2. REQUIRED COMPONENTS driver: build the consumer and load the Driver.
device="$build/tests/libmqss_test_multicore_device_v1_3_3.so"
[ -f "$device" ] || fail "missing $device (configure with the tests on)"
printf '%s MC\n' "$device" >"$scratch/qdmi.conf"
cmake -S "$consumer" -B "$scratch/consumer-required" -G Ninja \
  -DCMAKE_PREFIX_PATH="$full" >/dev/null ||
  fail "REQUIRED COMPONENTS driver failed against a full install"
cmake --build "$scratch/consumer-required" >/dev/null
QDMI_CONF="$scratch/qdmi.conf" \
  "$scratch/consumer-required/mqss-submitter-consumer" ||
  fail "the consumer could not load the installed Driver"

# OPTIONAL_COMPONENTS driver against the full install finds it.
cmake -S "$consumer" -B "$scratch/consumer-optional-full" -G Ninja \
  -DCMAKE_PREFIX_PATH="$full" -DMQSS_CONSUMER_DRIVER=OPTIONAL \
  -DMQSS_CONSUMER_EXPECT_DRIVER=ON >/dev/null ||
  fail "OPTIONAL_COMPONENTS driver did not find the installed driver"

# 3. An install without the `driver` component.
bare="$scratch/bare"
cmake --install "$build" --prefix "$bare" --component Unspecified >/dev/null
cmake -S "$consumer" -B "$scratch/consumer-optional-bare" -G Ninja \
  -DCMAKE_PREFIX_PATH="$bare" -DMQSS_CONSUMER_DRIVER=OPTIONAL \
  -DMQSS_CONSUMER_EXPECT_DRIVER=OFF >/dev/null ||
  fail "OPTIONAL_COMPONENTS driver failed without the driver component"
if cmake -S "$consumer" -B "$scratch/consumer-required-bare" -G Ninja \
  -DCMAKE_PREFIX_PATH="$bare" >/dev/null 2>&1; then
  fail "REQUIRED COMPONENTS driver succeeded without the driver component"
fi

# 4. An unknown required component fails, even next to `driver`.
if cmake -S "$consumer" -B "$scratch/consumer-unknown" -G Ninja \
  -DCMAKE_PREFIX_PATH="$full" "-DMQSS_CONSUMER_COMPONENTS=driver;bogus" \
  >/dev/null 2>&1; then
  fail "REQUIRED COMPONENTS bogus succeeded"
fi

# 5. A `driver`-only install: the binaries and the example config, no
#    library, no package config. Its binary is used by path.
only="$scratch/driver-only"
cmake --install "$build" --prefix "$only" --component driver >/dev/null
only_driver=$(find "$only" -path '*/mqss-qdmi-driver/libmqss_qdmi_driver_v1_3_3.so')
[ -n "$only_driver" ] || fail "no Driver binary in the driver-only install"
[ -f "$only/etc/mqss-qdmi-driver/qdmi.conf.example" ] ||
  fail "no qdmi.conf.example in the driver-only install"
if [ -d "$only/include" ] || find "$only" -name 'mqss-submitterConfig.cmake' | grep -q .; then
  fail "the driver-only install holds the library or its package config"
fi
QDMI_CONF="$scratch/qdmi.conf" \
  "$scratch/consumer-required/mqss-submitter-consumer" "$only_driver" ||
  fail "the driver-only install's Driver does not load by path"

echo "check-package: all packaging checks passed"
