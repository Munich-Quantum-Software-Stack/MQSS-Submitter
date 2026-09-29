/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The only translation unit that includes 1.3.2's vendored QDMI header --
// see src/CMakeLists.txt's `mqss_adapter_descriptor_1_3_2` object library,
// which links exactly `qdmi::v1.3.2` and nothing else.
#include <internal/Adapter.h>
#include <internal/AdapterDescriptor.h>
#include <internal/AdapterTraits.h>
#include <internal/adapters/AdapterFactories.h>
#include <mqss/submitter/Version.h>
#include <qdmi/constants.h>

namespace mqss::submitter::internal {

template <> struct AdapterTraits<SpecVersion{1, 3, 2}> {
  [[nodiscard]] static AdapterDescriptor describe() {
    static_assert(QDMI_DEVICE_PROPERTY_MAX == 17);
    static_assert(QDMI_DEVICE_PROPERTY_CHILDDEVICES == 16);
    static_assert(QDMI_PROGRAM_FORMAT_BATCHJOB == 9);
    static_assert(QDMI_PROGRAM_FORMAT_MAX == 10);

    AdapterDescriptor descriptor;
    descriptor.hasBatchJobs = true;
    descriptor.programFormatBatchJob = QDMI_PROGRAM_FORMAT_BATCHJOB;
    // Same client-visible header as 1.3.1. Unlike 1.3.1, a device library's
    // CHILDDEVICES answers QDMI_Child_Device, never a client handle; whatever
    // a Driver returns is checked against the Child Device rule at load time.
    descriptor.hasChildDevices = true;
    descriptor.devicePropertyChildDevices = QDMI_DEVICE_PROPERTY_CHILDDEVICES;
    return descriptor;
  }
};

AdapterDescriptor describeAdapter_1_3_2() {
  return Adapter<SpecVersion{1, 3, 2}>::describe();
}

} // namespace mqss::submitter::internal
