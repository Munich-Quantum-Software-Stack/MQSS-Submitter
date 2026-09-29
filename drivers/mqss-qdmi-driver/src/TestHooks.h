/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// The seams of the test-hooks build. In a production build every
// function here is an empty inline, and nothing is exported.

#include <cstddef>
#include <string>

namespace mqss::qdmi_driver {

#ifdef MQSS_QDMI_DRIVER_TEST_HOOKS
// Throws std::bad_alloc on the armed hit of the checkpoint `name`.
void checkpoint(const char *name);
// Appends "<action> <path> <prefix>" to the loader log.
void recordLoaderEvent(const char *action, const std::string &path,
                       const std::string &prefix);
// Returns true, instead of throwing, on the armed hit of the failure point
// `name`. mqss_qdmi_driver_test_arm_checkpoint arms both kinds.
bool failurePoint(const char *name);
#else
inline void checkpoint(const char * /*name*/) {}
inline bool failurePoint(const char * /*name*/) { return false; }
inline void recordLoaderEvent(const char * /*action*/,
                              const std::string & /*path*/,
                              const std::string & /*prefix*/) {}
#endif

} // namespace mqss::qdmi_driver

#ifdef MQSS_QDMI_DRIVER_TEST_HOOKS
#define MQSS_QDMI_DRIVER_TEST_EXPORT __attribute__((visibility("default")))
extern "C" {
// C-ABI test-hook exports, named like the QDMI functions they sit beside.
// NOLINTBEGIN(readability-identifier-naming)
// Arms the checkpoint `name`: its `nth` hit from now on (1-based) throws
// std::bad_alloc once. Arming another checkpoint replaces this one.
MQSS_QDMI_DRIVER_TEST_EXPORT void
mqss_qdmi_driver_test_arm_checkpoint(const char *name, int nth);
// The loader log: every successful open and close, in order.
MQSS_QDMI_DRIVER_TEST_EXPORT std::size_t
mqss_qdmi_driver_test_loader_log_size();
MQSS_QDMI_DRIVER_TEST_EXPORT const char *
mqss_qdmi_driver_test_loader_log_entry(std::size_t index);
// Disarms the checkpoint, clears the loader log, and clears the mark a failed
// finalize leaves.
MQSS_QDMI_DRIVER_TEST_EXPORT void mqss_qdmi_driver_test_reset();
// NOLINTEND(readability-identifier-naming)
}
#endif
