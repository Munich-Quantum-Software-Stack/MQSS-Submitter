/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Intentionally empty and QDMI-free: every supported Spec Version has its own
// factory in src/internal/adapters/AdapterDescriptor_*.cpp. A Spec Version
// registered before its Adapter is written gets a placeholder factory here.

#include <internal/AdapterDescriptor.h>
#include <internal/adapters/AdapterFactories.h>

namespace mqss::submitter::internal {} // namespace mqss::submitter::internal
