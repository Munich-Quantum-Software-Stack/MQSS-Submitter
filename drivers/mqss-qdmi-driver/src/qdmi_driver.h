/*
 * Copyright (c) 2024 - 2026 QDMI Maintainers
 * All rights reserved.
 *
 * Licensed under the Apache License v2.0 with LLVM Exceptions (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * https://llvm.org/LICENSE.txt
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
 * License for the specific language governing permissions and limitations under
 * the License.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/** @file
 * @brief The mqss-qdmi-driver entry points that client.h does not declare.
 * @details Derived from QDMI's examples/driver/qdmi_example_driver.h at tag
 * v1.3.3; see ../NOTICE.
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the QDMI driver.
 * @details Reads the config ($QDMI_CONF, or the build-time default path) and
 * loads and initializes every configured device library.
 * @return @ref QDMI_SUCCESS if every line loaded and initialized.
 * @return @ref QDMI_ERROR_BADSTATE if the driver is already initialized.
 * @return @ref QDMI_ERROR_OUTOFMEM if the driver's own allocation failed.
 * @return @ref QDMI_ERROR_FATAL for every other failure.
 */
int QDMI_driver_init();

/**
 * @brief Shutdown the QDMI driver.
 * @details Frees every session, then finalizes the device libraries in reverse
 * order.
 * @return @ref QDMI_SUCCESS, or @ref QDMI_ERROR_FATAL if a device library
 * failed to finalize. The driver is then unusable for the rest of the process.
 */
int QDMI_driver_shutdown();

#ifdef __cplusplus
} // extern "C"
#endif
