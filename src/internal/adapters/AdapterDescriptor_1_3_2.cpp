/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The only translation unit that includes 1.3.2's vendored QDMI header.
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
    static_assert(QDMI_PROGRAM_FORMAT_BATCHJOB == 9);
    static_assert(QDMI_PROGRAM_FORMAT_MAX == 10);

    AdapterDescriptor descriptor;
    descriptor.hasBatchJobs = true;
    descriptor.programFormatBatchJob = QDMI_PROGRAM_FORMAT_BATCHJOB;
    // The silent behavioral break this library exists to absorb -- same
    // client-visible header as 1.3.1, but child-device handles are now
    // session-parameter-only QDMI_Child_Device, never usable as a Device.
    descriptor.childDeviceHandleKind =
        ChildDeviceHandleKind::SessionParameterOnly;
    return descriptor;
  }
};

AdapterDescriptor describeAdapter_1_3_2() {
  return Adapter<SpecVersion{1, 3, 2}>::describe();
}

} // namespace mqss::submitter::internal
