/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <memory>
#include <utility>
#include <vector>

namespace mqss::submitter {

class Client;
class Device;

namespace internal {
/// @brief Opaque control block for a loaded QDMI Driver (defined in
/// `src/internal/`, never in a public header). Every `Device` and `Job`
/// derived from a `Driver` shares ownership of this same block, so the
/// Driver stays loaded for as long as any of them is alive.
class DriverImpl;
} // namespace internal

/// @brief A move-only, RAII handle to a loaded QDMI Driver. The Driver loads
/// its own Devices; use `devices()` to enumerate them.
class Driver {
public:
  Driver(const Driver &) = delete;
  Driver &operator=(const Driver &) = delete;
  Driver(Driver &&) noexcept = default;
  Driver &operator=(Driver &&) noexcept = default;
  ~Driver() = default;

  /// @brief Returns every Device this Driver has loaded.
  /// @return The Driver's loaded Devices.
  [[nodiscard]] std::vector<Device> devices() const;

private:
  friend class Client;

  /// @brief Constructs a Driver handle sharing ownership of an existing
  /// control block.
  /// @param impl The Driver's shared control block.
  explicit Driver(std::shared_ptr<internal::DriverImpl> impl)
      : impl_(std::move(impl)) {}

  std::shared_ptr<internal::DriverImpl> impl_;
};

} // namespace mqss::submitter
