/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// The only place the Driver calls dlopen, dlsym, and dlclose. The
// test-hooks build records every successful open and close.

#include <string>

namespace mqss::qdmi_driver {

// dlopen(path, RTLD_NOW | RTLD_LOCAL); nullptr on failure (see loaderError).
void *openLibrary(const std::string &path, const std::string &prefix);

// dlsym; nullptr if the symbol is missing (see loaderError).
void *findSymbol(void *handle, const std::string &name);

void closeLibrary(void *handle, const std::string &path,
                  const std::string &prefix);

// The dlerror() text of the last failed call above.
std::string loaderError();

// A reference to the Driver's own module, which keeps it loaded after a device
// library fails to finalize. acquireOwnModule takes the reference, or returns
// nullptr. releaseOwnModule drops it after a clean release.
// retainOwnModuleForever never drops it, and also marks the module
// RTLD_NODELETE where the loader allows; the leaked reference alone is what
// keeps the module loaded.
void *acquireOwnModule();
void releaseOwnModule(void *handle) noexcept;
void retainOwnModuleForever(void *handle) noexcept;

} // namespace mqss::qdmi_driver
