/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Loads the installed mqss-qdmi-driver by the path CMake resolved from
// mqss::qdmi_driver_v1_3_3, or by the path given as the only argument, with
// $QDMI_CONF set by the caller. Reports its top-level Devices and their Child
// Devices.

#include <iostream>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Driver.h>
#include <string>

int main(int argc, char **argv) {
  const std::string path = argc > 1 ? argv[1] : MQSS_CONSUMER_DRIVER_PATH;
  mqss::submitter::Client client;
  const auto driver = client.loadDriver(path, {});
  if (!driver) {
    std::cerr << "loadDriver(" << path
              << ") failed: " << driver.error().message() << '\n';
    return 1;
  }
  const auto devices = driver->devices();
  if (devices.empty()) {
    std::cerr << "the Driver reports no Devices\n";
    return 1;
  }
  for (const auto &device : devices) {
    const auto children = device.children();
    std::cout << device.name() << ": " << (children ? children->size() : 0U)
              << " Child Devices\n";
  }
  return 0;
}
