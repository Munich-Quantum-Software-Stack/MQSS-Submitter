/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <mqss/submitter/Device.h>
#include <mqss/submitter/Placement.h>

namespace mqss::submitter {

Placement Placement::Auto() { return Placement{Kind::Auto, nullptr, nullptr}; }

Placement Placement::Self() { return Placement{Kind::Self, nullptr, nullptr}; }

Placement Placement::On(const Device &child) {
  return Placement{Kind::On, child.rawDevice_, child.driver_};
}

} // namespace mqss::submitter
