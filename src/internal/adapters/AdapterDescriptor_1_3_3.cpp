/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The only translation unit that includes 1.3.3's vendored QDMI header --
// see cmake/CMakeLists.txt's `mqss_adapter_descriptor_1_3_3` object library,
// which links exactly `qdmi::v1.3.3` and nothing else.
#include <internal/Adapter.h>
#include <internal/AdapterDescriptor.h>
#include <internal/AdapterTraits.h>
#include <internal/adapters/AdapterFactories.h>
#include <mqss/submitter/Version.h>
#include <qdmi/client.h>
#include <qdmi/constants.h>

namespace mqss::submitter::internal {

template <> struct AdapterTraits<SpecVersion{1, 3, 3}> {
  [[nodiscard]] static AdapterDescriptor describe() {
    static_assert(QDMI_DEVICE_PROPERTY_QUEUELENGTH == 17);
    static_assert(QDMI_DEVICE_PROPERTY_MAX == 18);
    static_assert(QDMI_JOB_PROPERTY_QUEUEPOSITION == 4);
    static_assert(QDMI_JOB_PROPERTY_MAX == 5);
    static_assert(QDMI_PROGRAM_FORMAT_BATCHJOB == 9);
    static_assert(QDMI_PROGRAM_FORMAT_MAX == 10);

    AdapterDescriptor descriptor;
    descriptor.hasQueueLength = true;
    descriptor.devicePropertyQueueLength = QDMI_DEVICE_PROPERTY_QUEUELENGTH;
    descriptor.hasQueuePosition = true;
    descriptor.jobPropertyQueuePosition = QDMI_JOB_PROPERTY_QUEUEPOSITION;
    descriptor.hasBatchJobs = true;
    descriptor.programFormatBatchJob = QDMI_PROGRAM_FORMAT_BATCHJOB;
    // Not derivable from any client-visible header symbol -- QDMI_Child_Device
    // is a device.h typedef, and device.h is implemented by vendor Drivers,
    // not included by clients like this library. Hand-known from the spec's
    // documented 1.3.3 behavior.
    descriptor.childDeviceHandleKind =
        ChildDeviceHandleKind::SessionParameterOnly;
    descriptor.hasReattachment = true;
    return descriptor;
  }
};

AdapterDescriptor describeAdapter_1_3_3() {
  return Adapter<SpecVersion{1, 3, 3}>::describe();
}

} // namespace mqss::submitter::internal
