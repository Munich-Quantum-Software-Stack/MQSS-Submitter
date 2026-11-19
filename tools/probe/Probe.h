/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include "probe/ProbeOptions.h"
#include "probe/Report.h"

#include <mqss/submitter/Device.h>

namespace mqss::submitter::probe {

/// @brief Loads the Driver named in `options` and probes every Device it
/// reports, one `Section` per Device.
/// @param options The probe run's configuration.
/// @return The report. Never throws, and never reports failure other than as
/// rows: a Driver that cannot even be loaded yields a single-row Section.
[[nodiscard]] Report probeDriver(const ProbeOptions &options);

/// @brief Appends one Row per Device-level property and Capability.
/// @param device The Device being probed.
/// @param options The probe run's configuration.
/// @param section The Section to append to.
void appendDeviceProperties(Device &device, const ProbeOptions &options,
                            Section &section);

/// @brief Appends one Row per accessor of the Device's first Site and first
/// Operation. Only the first of each: the accessors are uniform across Sites
/// and Operations, so probing all of them would pad the report without
/// telling the reader anything new.
/// @param device The Device being probed.
/// @param section The Section to append to.
void appendSiteAndOperationRows(Device &device, Section &section);

/// @brief Appends one Row per Job call, including its Result-form
/// accessors, for a submitted Job and a second, throwaway Job that is
/// cancelled.
/// @param device The Device being probed.
/// @param options The probe run's configuration.
/// @param section The Section to append to.
void appendJobRows(Device &device, const ProbeOptions &options,
                   Section &section);

} // namespace mqss::submitter::probe
