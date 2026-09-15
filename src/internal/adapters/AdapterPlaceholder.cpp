/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Every supported Spec Version currently has a real factory of its own
// (see src/internal/adapters/AdapterDescriptor_*.cpp). This file is
// deliberately QDMI-free and kept as the wiring point for a placeholder
// factory should a future Spec Version be registered before its own
// per-version header content is written.

#include <internal/AdapterDescriptor.h>
#include <internal/adapters/AdapterFactories.h>

namespace mqss::submitter::internal {} // namespace mqss::submitter::internal
