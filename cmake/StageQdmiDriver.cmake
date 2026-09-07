# Copyright (c) 2026 MQSS Maintainers All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

# Copies one version's driver and device into a flat staging directory and
# writes its QDMI_CONF. Run by ExternalProject at build time via -P.

file(GLOB_RECURSE _driver "${BINARY_DIR}/*/libqdmi_example_driver.so")
if(NOT _driver)
  message(FATAL_ERROR "No libqdmi_example_driver.so under ${BINARY_DIR}")
endif()
list(GET _driver 0 _driver)

# The device library's name was passed in because the target is renamed at
# 1.3.0; its directory is globbed because the layout changed twice.
file(GLOB_RECURSE _device "${BINARY_DIR}/*/${DEVICE_LIB}")
if(NOT _device)
  message(
    FATAL_ERROR
      "No ${DEVICE_LIB} under ${BINARY_DIR}. The example device target for "
      "this version is probably named something else -- check the third field "
      "of its QRMCI_QDMI_VERSIONS row.")
endif()
list(GET _device 0 _device)

file(COPY_FILE "${_driver}" "${STAGE}/${DRIVER_LIB}")
file(COPY_FILE "${_device}" "${STAGE}/${DEVICE_LIB}")

# The conf names the device by ABSOLUTE path: the driver resolves it directly
# rather than through LD_LIBRARY_PATH. The conf file itself must sit in the
# test's working directory, because the driver only accepts a QDMI_CONF under
# the CWD or $HOME (Fact 12).
file(WRITE "${STAGE}/qdmi.conf" "${STAGE}/${DEVICE_LIB} CXX\n")

message(STATUS "Staged QDMI fixture in ${STAGE}")
