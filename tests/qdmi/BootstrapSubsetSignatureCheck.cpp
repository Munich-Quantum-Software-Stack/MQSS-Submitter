/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Compiled once per supported Spec Version (see tests/CMakeLists.txt), each
// time against that version's own vendored `qdmi/client.h`.
// The frozen bootstrap subset's signature identity across all 7 versions
// "the single largest correctness risk in the design"; this file is the
// artifact that turns a future divergence into a build failure here rather
// than a crash inside vendor code.

#include <cstddef>
#include <qdmi/client.h>
#include <type_traits>

namespace {

static_assert(
    std::is_same_v<decltype(QDMI_session_alloc), int(QDMI_Session *)>);
static_assert(std::is_same_v<decltype(QDMI_session_set_parameter),
                             int(QDMI_Session, QDMI_Session_Parameter,
                                 std::size_t, const void *)>);
static_assert(std::is_same_v<decltype(QDMI_session_init), int(QDMI_Session)>);
static_assert(std::is_same_v<decltype(QDMI_session_query_session_property),
                             int(QDMI_Session, QDMI_Session_Property,
                                 std::size_t, void *, std::size_t *)>);
static_assert(std::is_same_v<decltype(QDMI_device_query_device_property),
                             int(QDMI_Device, QDMI_Device_Property, std::size_t,
                                 void *, std::size_t *)>);

} // namespace
