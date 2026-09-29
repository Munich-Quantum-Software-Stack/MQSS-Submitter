#!/bin/sh
# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Checks an install of mqss-submitter with the `driver` component: both Driver
# binaries under <libdir>/mqss-qdmi-driver/, no test-hooks build,
# qdmi.conf.example under <sysconfdir>/mqss-qdmi-driver/, no qdmi.conf anywhere,
# and the driver export file next to the package config.
#
# Usage: tests/package/check-install-layout.sh <prefix>

set -eu

fail() {
  echo "check-install-layout: $*" >&2
  exit 1
}

[ $# -eq 1 ] || fail "usage: $0 <prefix>"
prefix=$1
[ -d "$prefix" ] || fail "no install at $prefix"

driver_dir=
for libdir in lib lib64; do
  if [ -d "$prefix/$libdir/mqss-qdmi-driver" ]; then
    driver_dir="$prefix/$libdir/mqss-qdmi-driver"
    package_dir="$prefix/$libdir/cmake/mqss-submitter"
  fi
done
[ -n "$driver_dir" ] || fail "no <libdir>/mqss-qdmi-driver/ under $prefix"

for id in 1_3_2 1_3_3; do
  [ -f "$driver_dir/libmqss_qdmi_driver_v$id.so" ] ||
    fail "missing $driver_dir/libmqss_qdmi_driver_v$id.so"
done
if find "$prefix" -name '*test_hooks*' | grep -q .; then
  fail "a test-hooks build of the Driver was installed"
fi

[ -f "$prefix/etc/mqss-qdmi-driver/qdmi.conf.example" ] ||
  fail "missing $prefix/etc/mqss-qdmi-driver/qdmi.conf.example"
if find "$prefix" -name qdmi.conf | grep -q .; then
  fail "a qdmi.conf was installed"
fi

[ -f "$package_dir/mqss-submitter-driverTargets.cmake" ] ||
  fail "missing $package_dir/mqss-submitter-driverTargets.cmake"

echo "check-install-layout: $prefix is complete"
