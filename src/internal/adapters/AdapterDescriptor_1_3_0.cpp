/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The only translation unit that includes 1.3.0's vendored QDMI header --
// see src/CMakeLists.txt's `mqss_adapter_descriptor_1_3_0` object library,
// which links exactly `qdmi::v1.3.0` and nothing else.
#include <internal/Adapter.h>
#include <internal/AdapterDescriptor.h>
#include <internal/AdapterTraits.h>
#include <internal/adapters/AdapterDescriptor12Family.h>
#include <internal/adapters/AdapterFactories.h>
#include <mqss/submitter/Version.h>
#include <qdmi/constants.h>

namespace mqss::submitter::internal {

template <>
struct AdapterTraits<SpecVersion{1, 3, 0}> : AdapterTraits12FamilyBase {};

AdapterDescriptor describeAdapter_1_3_0() {
  static_assert(QDMI_DEVICE_PROPERTY_MAX == 16);
  static_assert(QDMI_PROGRAM_FORMAT_MAX == 9);
  return Adapter<SpecVersion{1, 3, 0}>::describe();
}

} // namespace mqss::submitter::internal
