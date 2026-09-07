/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "DriverProbe.h"

#include "DriverLibraryPath.h"

#include <dlfcn.h>
#include <memory>
#include <string>
#include <tuple>

namespace mqss::submitter {

bool ProbeResult::admits(const AbiVersion &version) const noexcept {
  const auto asTuple = [](const AbiVersion &v) {
    return std::tuple{v.major, v.minor, v.patch};
  };
  return asTuple(lowest) <= asTuple(version) &&
         asTuple(version) <= asTuple(highest);
}

std::expected<ProbeResult, Error> probeDriver(std::string_view driverName) {
  const auto path = resolveDriverLibrary(driverName);
  if (!path) {
    return std::unexpected(path.error());
  }

  const std::unique_ptr<void, int (*)(void *)> handle(
      dlopen(path->c_str(), RTLD_LAZY | RTLD_LOCAL), &dlclose);
  if (!handle) {
    const char *const error = dlerror();
    return std::unexpected(Error{
        Error::Kind::DriverNotFound,
        "QDMI driver library '" + path->string() +
            "' failed to load: " + (error != nullptr ? error : "unknown")});
  }

  if (dlsym(handle.get(), "QDMI_job_query_property") == nullptr) {
    // Added in 1.2.0, the supported floor. Absent means 1.1.x or a driver
    // that is not QDMI at all. Either way there is no shim for it, and
    // guessing would mean calling QDMI_job_wait through the wrong arity --
    // undefined behaviour no later check could catch. Refuse (Fact 8).
    return std::unexpected(
        Error{Error::Kind::AbiMismatch,
              "driver does not export QDMI_job_query_property, so it predates "
              "the supported floor of QDMI 1.2.0"});
  }

  if (dlsym(handle.get(), "QDMI_session_retrieve_job_by_id") != nullptr) {
    return ProbeResult{{1, 3, 3}, {1, 3, 3}, false};
  }

  // 1.2.0 through 1.3.2 export an identical client function set. This is the
  // honest limit of probing, and why the declared version is load-bearing.
  return ProbeResult{{1, 2, 0}, {1, 3, 2}, false};
}

} // namespace mqss::submitter
