/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/// @file TestShimMatrix.cpp
/// @brief Drives one shim end to end against the example driver built from the
///        same QDMI version.
///
/// One process per version. ctest sets QRMCI_TEST_DRIVER_VERSION and a
/// matching working directory; see tests/unit/CMakeLists.txt.

#include <cstdlib>
#include <gtest/gtest.h>
#include <mqss/submitter/ISubmitter.h>
#include <mqss/submitter/VersionRegistry.h>
#include <string>
#include <vector>

namespace mqss::submitter {
namespace {

/// @brief A two-qubit Bell circuit, accepted by every supported version's
///        example device.
constexpr const char *kBellQasm2 = R"(OPENQASM 2.0;
include "qelib1.inc";
qreg q[2];
creg c[2];
h q[0];
cx q[0],q[1];
measure q -> c;
)";

/// @brief The version this process was told to exercise.
AbiVersion versionUnderTest() {
  const char *const text = std::getenv("QRMCI_TEST_DRIVER_VERSION");
  EXPECT_NE(text, nullptr) << "ctest must set QRMCI_TEST_DRIVER_VERSION";
  const auto parsed = parseAbiVersion(text != nullptr ? text : "");
  EXPECT_TRUE(parsed.has_value());
  return parsed.value_or(AbiVersion{});
}

/// @brief That version's traits row.
const VersionTraits &traitsUnderTest() {
  const auto *const row = findVersion(versionUnderTest());
  EXPECT_NE(row, nullptr) << "version under test is not in the registry";
  return *row;
}

/// @brief The logical driver name for the version under test.
std::string driverUnderTest() {
  std::string mangled = toString(versionUnderTest());
  for (char &character : mangled) {
    if (character == '.') {
      character = '_';
    }
  }
  return "qdmi_example_driver_" + mangled;
}

/// @brief Open a submitter on the version under test.
std::expected<std::unique_ptr<ISubmitter>, Error> openUnderTest() {
  return createSubmitter(driverUnderTest(), "", "device", "token",
                         toString(versionUnderTest()));
}

TEST(ShimMatrix, OpensItsOwnDriverAndReportsTheDevice) {
  const auto submitter = openUnderTest();
  ASSERT_TRUE(submitter.has_value())
      << toString(versionUnderTest()) << ": " << submitter.error().detail;

  const auto qubits = (*submitter)->getDeviceNumQubits();
  ASSERT_TRUE(qubits.has_value()) << qubits.error().detail;
  EXPECT_GT(*qubits, 0U);

  EXPECT_EQ((*submitter)->getDriverAbiVersion(), versionUnderTest());
}

TEST(ShimMatrix, RunsACircuitEndToEnd) {
  // The real proof, and the reason real drivers are built. A wrong shim
  // binding -- the declared version resolving to the wrong VersionTraits row,
  // or a driver's symbols being misread -- shows up here as a crash or as
  // garbage counts, and nowhere else in the suite.
  const auto submitter = openUnderTest();
  ASSERT_TRUE(submitter.has_value()) << submitter.error().detail;

  const std::vector<std::string> programs{kBellQasm2, kBellQasm2};
  const auto jobId =
      (*submitter)->submitJob(programs, 128, CircuitFormat::Qasm2);
  ASSERT_TRUE(jobId.has_value()) << jobId.error().detail;

  const auto histogram = (*submitter)->getJobResultHistogram(*jobId);
  ASSERT_TRUE(histogram.has_value()) << histogram.error().detail;

  // One entry per circuit -- every supported version submits N QDMI jobs for
  // N circuits (Fact 2; there is no native-batching alternative any more).
  ASSERT_EQ(histogram->size(), programs.size());
  for (const auto &circuit : *histogram) {
    ASSERT_TRUE(circuit.has_value());
    std::size_t shots = 0;
    for (const auto &[outcome, count] : *circuit) {
      shots += count;
    }
    EXPECT_EQ(shots, 128U);
  }
}

TEST(ShimMatrix, RefusesAFormatItsVersionCannotExpress) {
  if (traitsUnderTest().hasBatchJobFormat) {
    GTEST_SKIP() << "BatchJob exists from 1.3.1";
  }
  const auto submitter = openUnderTest();
  ASSERT_TRUE(submitter.has_value()) << submitter.error().detail;

  // Capability gating: below 1.3.1 the constant does not exist, so it must be
  // refused at the seam rather than emitted as some other version's value.
  const auto jobId =
      (*submitter)->submitJob({kBellQasm2}, 8, CircuitFormat::BatchJob);
  ASSERT_FALSE(jobId.has_value());
  EXPECT_EQ(jobId.error().kind, Error::Kind::InvalidArgument);
}

TEST(ShimMatrix, RejectsADeclarationTheProbeContradicts) {
  // Declaring 1.3.3 for a pre-1.3.3 driver IS detectable: only 1.3.3 exports
  // QDMI_session_retrieve_job_by_id, so the probe's band for every older
  // driver tops out at 1.3.2 and 1.3.3 falls outside it. Declaring 1.3.2 for
  // a 1.2.1 driver is NOT detectable -- see the Follow-up section.
  //
  // Revision 5: this test used to declare 1.4.0 and skip the 1.4.0 driver
  // (the one version that could answer about itself). 1.4.0 is out of scope
  // now, so the contradiction moves to the next real symbol boundary,
  // 1.3.3's retrieveJobById, and the skip condition moves with it.
  if (traitsUnderTest().hasRetrieveJobById) {
    GTEST_SKIP() << "the 1.3.3 driver really does have retrieveJobById";
  }
  const auto submitter =
      createSubmitter(driverUnderTest(), "", "device", "token", "1.3.3");
  ASSERT_FALSE(submitter.has_value());
  EXPECT_EQ(submitter.error().kind, Error::Kind::AbiMismatch);
}

} // namespace
} // namespace mqss::submitter
