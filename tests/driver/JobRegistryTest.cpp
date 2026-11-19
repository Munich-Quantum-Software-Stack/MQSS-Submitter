/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The live-Job registry: create_job, retrieve_job_by_id, job_free, unknown
// handles, and the calls the Driver only forwards.

#include "JobTestSupport.h"

#include <gtest/gtest.h>
#include <qdmi/client.h>
#include <string>

namespace mqss::qdmi_driver::testing {
namespace {

using JobRegistry = JobTest;

TEST_F(JobRegistry, CreatesTheDeviceJobOnTheDevicesOwnSession) {
  const QDMI_Job onParent = create(parent());
  const QDMI_Job onFirst = create(child(0));
  const QDMI_Job onSecond = create(child(1));
  EXPECT_EQ(mc_.jobCore(deviceJob(onParent)), kMulticoreTargetParent);
  EXPECT_EQ(mc_.jobCore(deviceJob(onFirst)), 0);
  EXPECT_EQ(mc_.jobCore(deviceJob(onSecond)), 1);
  EXPECT_EQ(id(onParent), "1"); // the device's own Job ID
  EXPECT_EQ(mc_.liveJobs(), 3U);
}

TEST_F(JobRegistry, NullArgumentsAreInvalidArgument) {
  QDMI_Job job = nullptr;
  EXPECT_EQ(api().deviceCreateJob(nullptr, &job), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(api().deviceCreateJob(parent(), nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(mc_.liveJobs(), 0U);
}

TEST_F(JobRegistry, FreeFreesTheDeviceJobOnce) {
  const QDMI_Job job = create(child(0));
  free(job);
  free(job); // no longer in the registry: ignored
  EXPECT_EQ(happened("job_free 1"), 1U);
  EXPECT_EQ(happened("job_double_free 1"), 0U);
  EXPECT_EQ(mc_.liveJobs(), 0U);
}

TEST_F(JobRegistry, FreeIgnoresNullAndUnknownPointers) {
  int notAJob = 0;
  free(nullptr);
  free(reinterpret_cast<QDMI_Job>(&notAJob));
  EXPECT_EQ(notAJob, 0);
  EXPECT_TRUE(eventsStartingWith(events(), "job_").empty());
}

TEST_F(JobRegistry, UnknownJobsAreInvalidArgumentEverywhere) {
  const QDMI_Job freed = create(parent());
  free(freed);
  int notAJob = 0;
  for (QDMI_Job job :
       {freed, reinterpret_cast<QDMI_Job>(&notAJob), QDMI_Job{nullptr}}) {
    std::size_t bytes = 0;
    QDMI_Job_Status status = QDMI_JOB_STATUS_CREATED;
    EXPECT_EQ(setProgram(job, "x"), QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(
        api().jobQueryProperty(job, QDMI_JOB_PROPERTY_ID, 0, nullptr, &bytes),
        QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(submit(job), QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(api().jobCancel(job), QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(api().jobCheck(job, &status), QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(api().jobWait(job, 0), QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(
        api().jobGetResults(job, QDMI_JOB_RESULT_SHOTS, 0, nullptr, &bytes),
        QDMI_ERROR_INVALIDARGUMENT);
  }
  EXPECT_TRUE(eventsStartingWith(events(), "use_after_free").empty());
}

TEST_F(JobRegistry, FailingDeviceCreateLeavesJobUntouched) {
  mc_.inject(MC_OP_CREATE_JOB, kMulticoreAnyDetail, 0, 1,
             QDMI_ERROR_PERMISSIONDENIED);
  int sentinel = 0;
  auto job = reinterpret_cast<QDMI_Job>(&sentinel);
  EXPECT_EQ(api().deviceCreateJob(child(0), &job), QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(job, reinterpret_cast<QDMI_Job>(&sentinel));
  EXPECT_EQ(mc_.liveJobs(), 0U);
  EXPECT_NE(create(child(0)), nullptr); // the registry still works
}

TEST_F(JobRegistry, AllocationFailureAfterTheDeviceJobFreesIt) {
  hooks_.armCheckpoint("job.after_device_job", 1);
  int sentinel = 0;
  auto job = reinterpret_cast<QDMI_Job>(&sentinel);
  EXPECT_EQ(api().deviceCreateJob(child(1), &job), QDMI_ERROR_OUTOFMEM);
  EXPECT_EQ(job, reinterpret_cast<QDMI_Job>(&sentinel));
  EXPECT_EQ(happened("job_create 1"), 1U);
  EXPECT_EQ(happened("job_free 1"), 1U);
  EXPECT_EQ(mc_.liveJobs(), 0U);
}

TEST_F(JobRegistry, ForwardsTheDevicesAnswersForCheckWaitCancelAndResults) {
  const QDMI_Job job = create(child(0));
  QDMI_Job_Status status = QDMI_JOB_STATUS_DONE;
  EXPECT_EQ(api().jobCheck(job, &status), QDMI_SUCCESS);
  EXPECT_EQ(status, QDMI_JOB_STATUS_CREATED);
  EXPECT_EQ(api().jobWait(job, 0), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(api().jobCancel(job), QDMI_ERROR_BADSTATE);
  std::size_t bytes = 0;
  EXPECT_EQ(api().jobGetResults(job, QDMI_JOB_RESULT_SHOTS, 0, nullptr, &bytes),
            QDMI_ERROR_BADSTATE);
}

TEST_F(JobRegistry, SessionFreeFreesOutstandingJobsBeforeDeviceSessions) {
  static_cast<void>(create(parent()));
  static_cast<void>(create(child(1)));
  session_->free();
  EXPECT_EQ(mc_.liveJobs(), 0U);
  EXPECT_TRUE(before("job_free 2", "session_free 3"));
  EXPECT_TRUE(before("job_free 1", "session_free 1"));
}

TEST_F(JobRegistry, DriverShutdownFreesOutstandingJobs) {
  static_cast<void>(create(child(0)));
  ASSERT_EQ(driver_.shutdown(), QDMI_SUCCESS);
  EXPECT_EQ(mc_.liveJobs(), 0U);
  EXPECT_TRUE(before("job_free 1", "finalize"));
}

#if MQSS_TEST_HAS_REATTACHMENT
TEST_F(JobRegistry, RetrievesAJobOnTheSameDevice) {
  const QDMI_Job original = create(child(0));
  QDMI_Job retrieved = nullptr;
  ASSERT_EQ(api().sessionRetrieveJobById(child(0), "1", &retrieved),
            QDMI_SUCCESS);
  EXPECT_NE(retrieved, original);
  EXPECT_EQ(id(retrieved), "1");
  EXPECT_EQ(happened("job_retrieve 2 1"), 1U);
  free(retrieved);
  EXPECT_EQ(happened("job_free 2"), 1U);
}

TEST_F(JobRegistry, RetrieveIsScopedToTheDevice) {
  static_cast<void>(create(child(0)));
  int sentinel = 0;
  auto job = reinterpret_cast<QDMI_Job>(&sentinel);
  EXPECT_EQ(api().sessionRetrieveJobById(child(1), "1", &job),
            QDMI_ERROR_NOTFOUND);
  EXPECT_EQ(job, reinterpret_cast<QDMI_Job>(&sentinel));
}

TEST_F(JobRegistry, RetrieveNullArgumentsAreInvalidArgument) {
  QDMI_Job job = nullptr;
  EXPECT_EQ(api().sessionRetrieveJobById(nullptr, "1", &job),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(api().sessionRetrieveJobById(parent(), nullptr, &job),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(api().sessionRetrieveJobById(parent(), "1", nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
}

// A device-Job cleanup that throws does not replace the original OUTOFMEM,
// and `out` stays untouched.
TEST_F(JobRegistry, ThrowingCleanupKeepsTheOriginalOutOfMemory) {
  hooks_.armCheckpoint("job.after_device_job", 1);
  mc_.throwOnJobFree(true);
  int sentinel = 0;
  auto job = reinterpret_cast<QDMI_Job>(&sentinel);
  EXPECT_EQ(api().deviceCreateJob(child(1), &job), QDMI_ERROR_OUTOFMEM);
  mc_.throwOnJobFree(false);
  EXPECT_EQ(job, reinterpret_cast<QDMI_Job>(&sentinel));
  EXPECT_EQ(happened("job_free 1"), 1U);
  EXPECT_EQ(mc_.liveJobs(), 0U);
  EXPECT_NE(create(child(1)), nullptr); // the registry still works
}

TEST_F(JobRegistry, AllocationFailureAfterRetrieveFreesTheDeviceJob) {
  static_cast<void>(create(parent()));
  hooks_.armCheckpoint("job.after_device_job", 1);
  int sentinel = 0;
  auto job = reinterpret_cast<QDMI_Job>(&sentinel);
  EXPECT_EQ(api().sessionRetrieveJobById(parent(), "1", &job),
            QDMI_ERROR_OUTOFMEM);
  EXPECT_EQ(job, reinterpret_cast<QDMI_Job>(&sentinel));
  EXPECT_EQ(happened("job_free 2"), 1U);
  EXPECT_EQ(mc_.liveJobs(), 1U);
}

TEST(JobRegistryNoReattachment, RetrieveIsNotSupportedWithoutTheDeviceSymbol) {
  const MulticoreControl mc(MQSS_TEST_MULTICORE_NO_REATTACHMENT_PATH);
  const TempConfig config(
      configLine(MQSS_TEST_MULTICORE_NO_REATTACHMENT_PATH, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  QDMI_Job job = nullptr;
  EXPECT_EQ(
      driver.api().sessionRetrieveJobById(session.devices().at(0), "1", &job),
      QDMI_ERROR_NOTSUPPORTED);
}
#endif

#if MQSS_TEST_HAS_REATTACHMENT
// Two config lines of one library are two configured devices. This test gives
// them distinct BASEURLs so the fixture can tell their device sessions apart.
// That is a choice of this test only: BASEURL is optional and need not be
// unique. A retrieve that the Driver routed to the other line's device
// session would find the Job and fail this test.
TEST(JobRegistryTwoDevices, RetrieveSearchesOnlyTheDeviceItIsCalledOn) {
  const MulticoreControl mc;
  const TempConfig config(
      configLine(MQSS_TEST_MULTICORE_PATH, "MC", "BASEURL=line-1") +
      configLine(MQSS_TEST_MULTICORE_PATH, "MC", "BASEURL=line-2"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  ClientSession session(driver.api());
  ASSERT_EQ(session.init(), QDMI_SUCCESS);
  const auto devices = session.devices(); // mc, core 0, core 1, twice
  ASSERT_EQ(devices.size(), 6U);
  QDMI_Job created = nullptr;
  ASSERT_EQ(driver.api().deviceCreateJob(devices.at(1), &created),
            QDMI_SUCCESS);
  QDMI_Job retrieved = nullptr;
  EXPECT_EQ(driver.api().sessionRetrieveJobById(devices.at(4), "1", &retrieved),
            QDMI_ERROR_NOTFOUND);
  EXPECT_EQ(driver.api().sessionRetrieveJobById(devices.at(1), "1", &retrieved),
            QDMI_SUCCESS);
}
#endif

} // namespace
} // namespace mqss::qdmi_driver::testing
