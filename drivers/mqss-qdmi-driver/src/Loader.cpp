/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "Loader.h"

#include "TestHooks.h"

#include <dlfcn.h>
#include <string>

namespace mqss::qdmi_driver {

void *openLibrary(const std::string &path, const std::string &prefix) {
  void *handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (handle == nullptr) {
    return nullptr;
  }
  // Until the caller owns `handle`, nobody else can close it: if logging the
  // open throws, close it here. Its open was never logged, so its close is
  // not logged either.
  try {
    checkpoint("loader.after_open");
    recordLoaderEvent("open", path, prefix);
  } catch (...) {
    dlclose(handle);
    throw;
  }
  return handle;
}

void *findSymbol(void *handle, const std::string &name) {
  dlerror(); // clear any stale error, so loaderError() reports this lookup
  return dlsym(handle, name.c_str());
}

void closeLibrary(void *handle, const std::string &path,
                  const std::string &prefix) {
  if (dlclose(handle) == 0) {
    recordLoaderEvent("close", path, prefix);
  }
}

std::string loaderError() {
  const char *error = dlerror();
  return error != nullptr ? error : "unknown loader error";
}

namespace {

// Any object in this module: dladdr maps its address to the module's path.
const char OwnModuleAnchor = 0;

const char *ownModulePath() {
  Dl_info info{};
  if (dladdr(&OwnModuleAnchor, &info) == 0) {
    return nullptr;
  }
  return info.dli_fname;
}

} // namespace

void *acquireOwnModule() {
  if (failurePoint("driver_init.own_module")) {
    return nullptr;
  }
  const char *path = ownModulePath();
  return path != nullptr ? dlopen(path, RTLD_NOW | RTLD_NOLOAD) : nullptr;
}

void releaseOwnModule(void *handle) noexcept {
  if (handle != nullptr) {
    dlclose(handle);
  }
}

void retainOwnModuleForever(void *handle) noexcept {
  static_cast<void>(handle); // deliberately never dlclose'd
  if (const char *path = ownModulePath(); path != nullptr) {
    static_cast<void>(dlopen(path, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE));
  }
}

} // namespace mqss::qdmi_driver
