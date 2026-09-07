/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file TestDriverProbe.cpp
/// @brief The symbol ladder, against all seven real drivers.

#include "DriverProbe.h"

#include <gtest/gtest.h>

namespace mqss::submitter {
namespace {

TEST(DriverProbeTest, ReportsAMissingDriver) {
  const auto probe = probeDriver("definitely-not-a-driver");
  ASSERT_FALSE(probe.has_value());
  EXPECT_EQ(probe.error().kind, Error::Kind::DriverNotFound);
}

// Revision 5 removed "ReadsAnExactVersionFromAOneFourDriver": it exercised
// QDMI_driver_get_client_abi_version, present only at the now-dropped 1.4.0.
// With 1.4.0 out of scope, no supported driver can ever answer exactly (Fact
// 8) -- every case below narrows to a range instead.

TEST(DriverProbeTest, RejectsADriverWithoutJobQueryProperty) {
  // QDMI_job_query_property arrived in 1.2.0, the supported floor. A driver
  // lacking it is 1.1.x or broken; either way it is not something this build
  // has a shim for, and binding one would mean calling QDMI_job_wait through
  // the wrong arity. The probe must refuse rather than narrow (Fact 8).
  //
  // There is no 1.1 fixture -- 1.1 is out of scope -- so this exercises the
  // rejection path with the real 1.2.x example *device* library: it exports
  // QDMI_Device entry points, not QDMI_driver_init or
  // QDMI_job_query_property, so it is a genuine QDMI artifact that still has
  // none of a driver's symbols.
  const auto probe = probeDriver("cxx_device");
  ASSERT_FALSE(probe.has_value());
  EXPECT_EQ(probe.error().kind, Error::Kind::AbiMismatch);
  EXPECT_NE(probe.error().detail.find("QDMI_job_query_property"),
            std::string::npos);
}

TEST(DriverProbeTest, NarrowsOneTwoZeroToTheIndistinguishableBand) {
  // 1.2.0 through 1.3.2 export the same symbols, so the probe can only report
  // a band. This is why config declares and the probe confirms (Fact 8).
  const auto probe = probeDriver("qdmi_example_driver_1_2_0");
  ASSERT_TRUE(probe.has_value()) << probe.error().detail;
  EXPECT_FALSE(probe->exact);
  EXPECT_EQ(probe->lowest, (AbiVersion{1, 2, 0}));
  EXPECT_EQ(probe->highest, (AbiVersion{1, 3, 2}));
}

TEST(DriverProbeTest, NarrowsOneThreeThreeByRetrieveJobById) {
  const auto probe = probeDriver("qdmi_example_driver_1_3_3");
  ASSERT_TRUE(probe.has_value()) << probe.error().detail;
  EXPECT_FALSE(probe->exact);
  EXPECT_EQ(probe->lowest, (AbiVersion{1, 3, 3}));
}

TEST(DriverProbeTest, CannotSeparateOneTwoFromEarlyOneThree) {
  // The honest limit of probing: 1.2.0 through 1.3.2 export an identical
  // client function set. The range is what the config must disambiguate.
  for (const char *name :
       {"qdmi_example_driver_1_2_0", "qdmi_example_driver_1_2_1",
        "qdmi_example_driver_1_2_2", "qdmi_example_driver_1_3_0",
        "qdmi_example_driver_1_3_1", "qdmi_example_driver_1_3_2"}) {
    const auto probe = probeDriver(name);
    ASSERT_TRUE(probe.has_value()) << name << ": " << probe.error().detail;
    EXPECT_FALSE(probe->exact) << name;
    EXPECT_EQ(probe->lowest, (AbiVersion{1, 2, 0})) << name;
    EXPECT_EQ(probe->highest, (AbiVersion{1, 3, 2})) << name;
  }
}

TEST(DriverProbeTest, AdmitsEveryVersionInsideTheRange) {
  const ProbeResult range{{1, 2, 0}, {1, 3, 2}, false};
  EXPECT_TRUE(range.admits({1, 2, 0}));
  EXPECT_TRUE(range.admits({1, 3, 0}));
  EXPECT_TRUE(range.admits({1, 3, 2}));
  EXPECT_FALSE(range.admits({1, 1, 0}));
  EXPECT_FALSE(range.admits({1, 3, 3}));
  EXPECT_FALSE(range.admits({1, 3, 4}));
}

} // namespace
} // namespace mqss::submitter
