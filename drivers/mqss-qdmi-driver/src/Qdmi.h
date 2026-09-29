/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// Every Driver source includes QDMI through this header, never directly.
//
// The Driver builds with hidden visibility. client.h and qdmi_driver.h declare
// the Driver's exports without a visibility attribute, so they are declared
// with default visibility here, and each definition inherits it. A source that
// included client.h on its own would declare them hidden and could hide the
// export.
//
// The unloading rule: Driver sources use no std::ranges algorithms and no
// inline variables. Both create STB_GNU_UNIQUE symbols, which stop dlclose
// from ever unloading the Driver. Use the <algorithm> iterator overloads
// instead.
#pragma GCC visibility push(default)
#include "qdmi/client.h" // IWYU pragma: export
#include "qdmi_driver.h" // IWYU pragma: export
#pragma GCC visibility pop

#include "qdmi/device.h" // IWYU pragma: export
