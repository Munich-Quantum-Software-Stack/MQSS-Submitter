/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <array>
#include <internal/AdapterDescriptor.h>
#include <internal/AdapterRegistry.h>
#include <internal/SupportedAdapters.h>
#include <internal/adapters/AdapterFactories.h>

namespace mqss::submitter::internal {

const AdapterRegistry<AdapterDescriptor, 7> SupportedAdapterRegistry{
    std::array<AdapterRegistryEntry<AdapterDescriptor>, 7>{{
        {.version = {1, 2, 0}, .descriptor = describeAdapter_1_2_0()},
        {.version = {1, 2, 1}, .descriptor = describeAdapter_1_2_1()},
        {.version = {1, 2, 2}, .descriptor = describeAdapter_1_2_2()},
        {.version = {1, 3, 0}, .descriptor = describeAdapter_1_3_0()},
        {.version = {1, 3, 1}, .descriptor = describeAdapter_1_3_1()},
        {.version = {1, 3, 2}, .descriptor = describeAdapter_1_3_2()},
        {.version = {1, 3, 3}, .descriptor = describeAdapter_1_3_3()},
    }}};

} // namespace mqss::submitter::internal
