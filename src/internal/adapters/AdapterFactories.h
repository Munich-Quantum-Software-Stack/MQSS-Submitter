/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <internal/AdapterDescriptor.h>

// Version-neutral factory functions declared in a header that includes no
// QDMI types -- each is defined in its own translation unit that includes
// exactly one vendored QDMI header (see src/internal/adapters/).
namespace mqss::submitter::internal {

[[nodiscard]] AdapterDescriptor describeAdapter_1_2_0();
[[nodiscard]] AdapterDescriptor describeAdapter_1_2_1();
[[nodiscard]] AdapterDescriptor describeAdapter_1_2_2();
[[nodiscard]] AdapterDescriptor describeAdapter_1_3_0();
[[nodiscard]] AdapterDescriptor describeAdapter_1_3_1();
[[nodiscard]] AdapterDescriptor describeAdapter_1_3_2();
[[nodiscard]] AdapterDescriptor describeAdapter_1_3_3();

} // namespace mqss::submitter::internal
