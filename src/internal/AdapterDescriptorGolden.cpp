/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <internal/AdapterDescriptorGolden.h>
#include <sstream>

namespace mqss::submitter::internal {

std::string toGoldenString(const AdapterDescriptor &descriptor) {
  std::ostringstream out;
  out << "hasQueueLength=" << descriptor.hasQueueLength << '\n';
  out << "devicePropertyQueueLength=" << descriptor.devicePropertyQueueLength
      << '\n';
  out << "hasQueuePosition=" << descriptor.hasQueuePosition << '\n';
  out << "jobPropertyQueuePosition=" << descriptor.jobPropertyQueuePosition
      << '\n';
  out << "hasBatchJobs=" << descriptor.hasBatchJobs << '\n';
  out << "programFormatBatchJob=" << descriptor.programFormatBatchJob << '\n';
  out << "hasChildDevices=" << descriptor.hasChildDevices << '\n';
  out << "devicePropertyChildDevices=" << descriptor.devicePropertyChildDevices
      << '\n';
  out << "hasReattachment=" << descriptor.hasReattachment << '\n';
  return out.str();
}

} // namespace mqss::submitter::internal
