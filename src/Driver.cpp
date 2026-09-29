/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <internal/DriverImpl.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Driver.h>

namespace mqss::submitter {

std::vector<Device> Driver::devices() const {
  std::vector<Device> result;
  result.reserve(impl_->devices().size());
  for (const auto &record : impl_->devices()) {
    // Child Devices are reached through their Parent Device's children().
    if (record.parent.has_value()) {
      continue;
    }
    // Driver::devices() enumerates generically -- no caller-supplied Device
    // ID applies here, so it defaults to the Device name.
    result.push_back(
        Device{record.name, record.name,
               static_cast<internal::RawDevice *>(record.rawDevice), impl_});
  }
  return result;
}

} // namespace mqss::submitter
