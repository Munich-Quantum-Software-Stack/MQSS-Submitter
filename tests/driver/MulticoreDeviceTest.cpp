/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Pins down the multicore device library's own behavior by calling its
// MC_QDMI_device_* functions directly, without the Driver.

#include "DriverTestSupport.h"

#include <array>
#include <cstddef>
#include <gtest/gtest.h>
#include <qdmi/device.h>
#include <string>
#include <vector>

namespace mqss::qdmi_driver::testing {
namespace {

struct McApi {
  decltype(&QDMI_device_initialize) initialize;
  decltype(&QDMI_device_finalize) finalize;
  decltype(&QDMI_device_session_alloc) sessionAlloc;
  decltype(&QDMI_device_session_set_parameter) sessionSetParameter;
  decltype(&QDMI_device_session_init) sessionInit;
  decltype(&QDMI_device_session_free) sessionFree;
  decltype(&QDMI_device_session_query_device_property) queryDeviceProperty;
  decltype(&QDMI_device_session_create_device_job) createJob;
  decltype(&QDMI_device_job_set_parameter) jobSetParameter;
  decltype(&QDMI_device_job_submit) jobSubmit;
  decltype(&QDMI_device_job_cancel) jobCancel;
  decltype(&QDMI_device_job_check) jobCheck;
  decltype(&QDMI_device_job_wait) jobWait;
  decltype(&QDMI_device_job_get_results) jobGetResults;
  decltype(&QDMI_device_job_free) jobFree;
};

McApi resolveMc(const LoadedModule &module) {
  return McApi{
      .initialize = module.symbol<decltype(QDMI_device_initialize)>(
          "MC_QDMI_device_initialize"),
      .finalize = module.symbol<decltype(QDMI_device_finalize)>(
          "MC_QDMI_device_finalize"),
      .sessionAlloc = module.symbol<decltype(QDMI_device_session_alloc)>(
          "MC_QDMI_device_session_alloc"),
      .sessionSetParameter =
          module.symbol<decltype(QDMI_device_session_set_parameter)>(
              "MC_QDMI_device_session_set_parameter"),
      .sessionInit = module.symbol<decltype(QDMI_device_session_init)>(
          "MC_QDMI_device_session_init"),
      .sessionFree = module.symbol<decltype(QDMI_device_session_free)>(
          "MC_QDMI_device_session_free"),
      .queryDeviceProperty =
          module.symbol<decltype(QDMI_device_session_query_device_property)>(
              "MC_QDMI_device_session_query_device_property"),
      .createJob =
          module.symbol<decltype(QDMI_device_session_create_device_job)>(
              "MC_QDMI_device_session_create_device_job"),
      .jobSetParameter = module.symbol<decltype(QDMI_device_job_set_parameter)>(
          "MC_QDMI_device_job_set_parameter"),
      .jobSubmit = module.symbol<decltype(QDMI_device_job_submit)>(
          "MC_QDMI_device_job_submit"),
      .jobCancel = module.symbol<decltype(QDMI_device_job_cancel)>(
          "MC_QDMI_device_job_cancel"),
      .jobCheck = module.symbol<decltype(QDMI_device_job_check)>(
          "MC_QDMI_device_job_check"),
      .jobWait = module.symbol<decltype(QDMI_device_job_wait)>(
          "MC_QDMI_device_job_wait"),
      .jobGetResults = module.symbol<decltype(QDMI_device_job_get_results)>(
          "MC_QDMI_device_job_get_results"),
      .jobFree = module.symbol<decltype(QDMI_device_job_free)>(
          "MC_QDMI_device_job_free"),
  };
}

std::string queryName(const McApi &mc, QDMI_Device_Session session) {
  std::size_t bytes = 0;
  EXPECT_EQ(mc.queryDeviceProperty(session, QDMI_DEVICE_PROPERTY_NAME, 0,
                                   nullptr, &bytes),
            QDMI_SUCCESS);
  std::string name(bytes, '\0');
  EXPECT_EQ(mc.queryDeviceProperty(session, QDMI_DEVICE_PROPERTY_NAME, bytes,
                                   name.data(), nullptr),
            QDMI_SUCCESS);
  name.resize(bytes > 0 ? bytes - 1 : 0);
  return name;
}

QDMI_Device_Session openSession(const McApi &mc) {
  QDMI_Device_Session session = nullptr;
  EXPECT_EQ(mc.sessionAlloc(&session), QDMI_SUCCESS);
  EXPECT_EQ(mc.sessionInit(session), QDMI_SUCCESS);
  return session;
}

TEST(MulticoreDevice, ParentListsTwoChildDevicesThatSelectCores) {
  const MulticoreControl control;
  const McApi mc = resolveMc(control.module());
  ASSERT_EQ(mc.initialize(), QDMI_SUCCESS);
  QDMI_Device_Session parent = openSession(mc);
  EXPECT_EQ(queryName(mc, parent), "mc");

  std::size_t bytes = 0;
  ASSERT_EQ(mc.queryDeviceProperty(parent, QDMI_DEVICE_PROPERTY_CHILDDEVICES, 0,
                                   nullptr, &bytes),
            QDMI_SUCCESS);
  ASSERT_EQ(bytes, 2 * sizeof(QDMI_Child_Device));
  std::array<QDMI_Child_Device, 2> children{};
  ASSERT_EQ(mc.queryDeviceProperty(parent, QDMI_DEVICE_PROPERTY_CHILDDEVICES,
                                   bytes, children.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_NE(children[0], nullptr);
  EXPECT_NE(children[0], children[1]);

  QDMI_Device_Session child = nullptr;
  ASSERT_EQ(mc.sessionAlloc(&child), QDMI_SUCCESS);
  ASSERT_EQ(mc.sessionSetParameter(child,
                                   QDMI_DEVICE_SESSION_PARAMETER_CHILDDEVICE,
                                   sizeof(QDMI_Child_Device), children[1]),
            QDMI_SUCCESS);
  ASSERT_EQ(mc.sessionInit(child), QDMI_SUCCESS);
  EXPECT_EQ(queryName(mc, child), "mc-core-1");
  EXPECT_EQ(control.sessionCore(1), kMulticoreTargetParent);
  EXPECT_EQ(control.sessionCore(2), 1);
  EXPECT_EQ(mc.queryDeviceProperty(child, QDMI_DEVICE_PROPERTY_CHILDDEVICES, 0,
                                   nullptr, &bytes),
            QDMI_ERROR_NOTSUPPORTED);

  mc.sessionFree(child);
  mc.sessionFree(parent);
  EXPECT_EQ(control.liveSessions(), 0U);
  ASSERT_EQ(mc.finalize(), QDMI_SUCCESS);
  EXPECT_EQ(control.events(),
            (std::vector<std::string>{"initialize", "session_alloc 1",
                                      "session_init 1", "session_alloc 2",
                                      "session_init 2", "session_free 2",
                                      "session_free 1", "finalize"}));
}

TEST(MulticoreDevice, RecordsStringParametersPerSession) {
  const MulticoreControl control;
  const McApi mc = resolveMc(control.module());
  QDMI_Device_Session session = nullptr;
  ASSERT_EQ(mc.sessionAlloc(&session), QDMI_SUCCESS);
  const std::string token = "tok=en";
  ASSERT_EQ(mc.sessionSetParameter(session, QDMI_DEVICE_SESSION_PARAMETER_TOKEN,
                                   token.size() + 1, token.c_str()),
            QDMI_SUCCESS);
  const std::string custom = "two";
  ASSERT_EQ(mc.sessionSetParameter(session,
                                   QDMI_DEVICE_SESSION_PARAMETER_CUSTOM2,
                                   custom.size() + 1, custom.c_str()),
            QDMI_SUCCESS);
  EXPECT_EQ(control.sessionParameter(1, QDMI_DEVICE_SESSION_PARAMETER_TOKEN),
            "tok=en");
  EXPECT_EQ(control.sessionParameter(1, QDMI_DEVICE_SESSION_PARAMETER_CUSTOM2),
            "two");
  EXPECT_EQ(control.sessionParameter(1, QDMI_DEVICE_SESSION_PARAMETER_BASEURL),
            std::nullopt);
  EXPECT_EQ(mc.sessionSetParameter(
                session, QDMI_DEVICE_SESSION_PARAMETER_AUTHFILE, 2, "x"),
            QDMI_ERROR_NOTSUPPORTED);
  mc.sessionFree(session);
}

TEST(MulticoreDevice, InjectionsFailOrWarnTheChosenCall) {
  const MulticoreControl control;
  const McApi mc = resolveMc(control.module());
  control.inject(MC_OP_SESSION_INIT, kMulticoreAnyDetail, kMulticoreTargetAny,
                 2, QDMI_ERROR_FATAL);
  control.inject(MC_OP_QUERY_DEVICE_PROPERTY, QDMI_DEVICE_PROPERTY_NAME,
                 kMulticoreTargetParent, 1, QDMI_WARN_GENERAL);
  QDMI_Device_Session first = openSession(mc);
  QDMI_Device_Session second = nullptr;
  ASSERT_EQ(mc.sessionAlloc(&second), QDMI_SUCCESS);
  EXPECT_EQ(mc.sessionInit(second), QDMI_ERROR_FATAL);
  EXPECT_EQ(mc.sessionInit(second), QDMI_SUCCESS);

  std::array<char, 8> name{};
  EXPECT_EQ(mc.queryDeviceProperty(first, QDMI_DEVICE_PROPERTY_NAME,
                                   name.size(), name.data(), nullptr),
            QDMI_WARN_GENERAL);
  EXPECT_EQ(std::string(name.data()), "mc");
  mc.sessionFree(second);
  mc.sessionFree(first);
  EXPECT_EQ(control.events(),
            (std::vector<std::string>{"session_alloc 1", "session_init 1",
                                      "session_alloc 2", "session_init 2",
                                      "session_free 2", "session_free 1"}));
}

TEST(MulticoreDevice, AnswersTheConfiguredLibraryVersionAndChildModes) {
  const MulticoreControl control;
  const McApi mc = resolveMc(control.module());
  QDMI_Device_Session session = openSession(mc);
  std::array<char, 16> version{};
  ASSERT_EQ(mc.queryDeviceProperty(session, QDMI_DEVICE_PROPERTY_LIBRARYVERSION,
                                   version.size(), version.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(std::string(version.data()), MQSS_TEST_SPEC_VERSION);

  control.setLibraryVersion(std::string_view("1.3", 3));
  std::size_t bytes = 0;
  ASSERT_EQ(mc.queryDeviceProperty(session, QDMI_DEVICE_PROPERTY_LIBRARYVERSION,
                                   0, nullptr, &bytes),
            QDMI_SUCCESS);
  EXPECT_EQ(bytes, 3U);

  control.setChildDevicesMode(MC_CHILDREN_NOT_SUPPORTED);
  EXPECT_EQ(mc.queryDeviceProperty(session, QDMI_DEVICE_PROPERTY_CHILDDEVICES,
                                   0, nullptr, &bytes),
            QDMI_ERROR_NOTSUPPORTED);
  control.setChildDevicesMode(MC_CHILDREN_BAD_SIZE);
  ASSERT_EQ(mc.queryDeviceProperty(session, QDMI_DEVICE_PROPERTY_CHILDDEVICES,
                                   0, nullptr, &bytes),
            QDMI_SUCCESS);
  EXPECT_EQ(bytes % sizeof(QDMI_Child_Device), 1U);
  control.setChildDevicesMode(MC_CHILDREN_REPEATED_HANDLE);
  std::array<QDMI_Child_Device, 2> children{};
  ASSERT_EQ(mc.queryDeviceProperty(session, QDMI_DEVICE_PROPERTY_CHILDDEVICES,
                                   sizeof(children), children.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(children[0], children[1]);
  mc.sessionFree(session);
}

} // namespace
// A child session on core `core`, from the parent's CHILDDEVICES list.
QDMI_Device_Session openChildSession(const McApi &mc,
                                     QDMI_Device_Session parent, int core) {
  std::array<QDMI_Child_Device, 2> children{};
  EXPECT_EQ(mc.queryDeviceProperty(parent, QDMI_DEVICE_PROPERTY_CHILDDEVICES,
                                   sizeof(children), children.data(), nullptr),
            QDMI_SUCCESS);
  QDMI_Device_Session child = nullptr;
  EXPECT_EQ(mc.sessionAlloc(&child), QDMI_SUCCESS);
  EXPECT_EQ(mc.sessionSetParameter(child,
                                   QDMI_DEVICE_SESSION_PARAMETER_CHILDDEVICE,
                                   sizeof(QDMI_Child_Device),
                                   children.at(static_cast<std::size_t>(core))),
            QDMI_SUCCESS);
  EXPECT_EQ(mc.sessionInit(child), QDMI_SUCCESS);
  return child;
}

int setFormat(const McApi &mc, QDMI_Device_Job job,
              QDMI_Program_Format format) {
  return mc.jobSetParameter(job, QDMI_DEVICE_JOB_PARAMETER_PROGRAMFORMAT,
                            sizeof(format), &format);
}

int setProgram(const McApi &mc, QDMI_Device_Job job, const void *data,
               std::size_t size) {
  return mc.jobSetParameter(job, QDMI_DEVICE_JOB_PARAMETER_PROGRAM, size, data);
}

TEST(MulticoreDevice, RunsJobsAndBatchesAndRecordsThem) {
  const MulticoreControl control;
  const McApi mc = resolveMc(control.module());
  QDMI_Device_Session session = openSession(mc);
  QDMI_Device_Job a = nullptr;
  QDMI_Device_Job b = nullptr;
  QDMI_Device_Job batch = nullptr;
  ASSERT_EQ(mc.createJob(session, &a), QDMI_SUCCESS);
  ASSERT_EQ(mc.createJob(session, &b), QDMI_SUCCESS);
  ASSERT_EQ(mc.createJob(session, &batch), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(mc, a, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(mc, b, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  EXPECT_EQ(setProgram(mc, b, "y", 0), QDMI_ERROR_INVALIDARGUMENT);
  ASSERT_EQ(setProgram(mc, a, "x", 1), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(mc, b, "y", 1), QDMI_SUCCESS);

  ASSERT_EQ(setFormat(mc, batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  const QDMI_Device_Job none = nullptr;
  EXPECT_EQ(setProgram(mc, batch, &none, 0), QDMI_ERROR_INVALIDARGUMENT);
  const std::array<QDMI_Device_Job, 2> members{a, b};
  ASSERT_EQ(setProgram(mc, batch, members.data(), sizeof(members)),
            QDMI_SUCCESS);
  EXPECT_EQ(control.batches(),
            (std::vector<AcceptedBatch>{{.owner = 3, .members = {1, 2}}}));

  control.holdBatches(true);
  ASSERT_EQ(mc.jobSubmit(batch), QDMI_SUCCESS);
  EXPECT_EQ(mc.jobWait(a, 1), QDMI_ERROR_TIMEOUT);
  EXPECT_EQ(mc.jobCancel(a), QDMI_ERROR_NOTSUPPORTED);
  std::size_t bytes = 0;
  EXPECT_EQ(mc.jobGetResults(batch, QDMI_JOB_RESULT_SHOTS, 0, nullptr, &bytes),
            QDMI_ERROR_NOTSUPPORTED);
  control.holdBatches(false);
  QDMI_Job_Status status = QDMI_JOB_STATUS_CREATED;
  ASSERT_EQ(mc.jobCheck(a, &status), QDMI_SUCCESS);
  EXPECT_EQ(status, QDMI_JOB_STATUS_DONE);
  EXPECT_EQ(mc.jobGetResults(a, QDMI_JOB_RESULT_SHOTS, 0, nullptr, &bytes),
            QDMI_SUCCESS);

  // Freeing a member while its batch Job lives is recorded.
  mc.jobFree(a);
  mc.jobFree(batch);
  mc.jobFree(b);
  mc.jobFree(b);
  const auto events = control.events();
  EXPECT_EQ(countOf(events, "member_freed_before_batch 1"), 1U);
  EXPECT_EQ(countOf(events, "member_freed_before_batch 2"), 0U);
  EXPECT_EQ(countOf(events, "job_double_free 2"), 1U);
  EXPECT_EQ(control.liveJobs(), 0U);
  mc.sessionFree(session);
}

TEST(MulticoreDevice, BatchOnlyAndEmptyBatchControls) {
  const MulticoreControl control;
  const McApi mc = resolveMc(control.module());
  QDMI_Device_Session parent = openSession(mc);
  QDMI_Device_Session child = openChildSession(mc, parent, 1);
  control.setBatchOnly(true);
  QDMI_Device_Job childJob = nullptr;
  QDMI_Device_Job parentJob = nullptr;
  ASSERT_EQ(mc.createJob(child, &childJob), QDMI_SUCCESS);
  ASSERT_EQ(mc.createJob(parent, &parentJob), QDMI_SUCCESS);
  EXPECT_EQ(control.jobCore(1), 1);
  EXPECT_EQ(control.jobCore(2), kMulticoreTargetParent);
  ASSERT_EQ(setProgram(mc, childJob, "x", 1), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(mc, parentJob, "x", 1), QDMI_SUCCESS);
  EXPECT_EQ(mc.jobSubmit(childJob), QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_EQ(mc.jobSubmit(parentJob), QDMI_SUCCESS);

  control.setAcceptEmptyBatch(true);
  QDMI_Device_Job batch = nullptr;
  ASSERT_EQ(mc.createJob(parent, &batch), QDMI_SUCCESS);
  ASSERT_EQ(setFormat(mc, batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  const QDMI_Device_Job none = nullptr;
  EXPECT_EQ(setProgram(mc, batch, &none, 0), QDMI_SUCCESS);
  EXPECT_EQ(mc.jobSubmit(batch), QDMI_SUCCESS);
  mc.jobFree(batch);
  mc.jobFree(parentJob);
  mc.jobFree(childJob);
  mc.sessionFree(child);
  mc.sessionFree(parent);
}

TEST(MulticoreDevice, FormatSubmitAndBatchControlsForJobPlacement) {
  const MulticoreControl control;
  const McApi mc = resolveMc(control.module());
  QDMI_Device_Session parent = openSession(mc);
  QDMI_Device_Session child = openChildSession(mc, parent, 0);

  // SUPPORTEDPROGRAMFORMATS lists QASM2 only.
  std::array<QDMI_Program_Format, 2> formats{};
  std::size_t bytes = 0;
  ASSERT_EQ(mc.queryDeviceProperty(parent,
                                   QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS,
                                   sizeof(formats), formats.data(), &bytes),
            QDMI_SUCCESS);
  EXPECT_EQ(bytes, sizeof(QDMI_Program_Format));
  EXPECT_EQ(formats[0], QDMI_PROGRAM_FORMAT_QASM2);

  // A SET_FORMAT injection matches only its own format, on its nth call.
  control.inject(MC_OP_SET_FORMAT, QDMI_PROGRAM_FORMAT_BATCHJOB,
                 kMulticoreTargetParent, 1, QDMI_ERROR_NOTSUPPORTED);
  QDMI_Device_Job refused = nullptr;
  ASSERT_EQ(mc.createJob(parent, &refused), QDMI_SUCCESS); // job 1
  EXPECT_EQ(setFormat(mc, refused, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  EXPECT_EQ(setFormat(mc, refused, QDMI_PROGRAM_FORMAT_BATCHJOB),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(setFormat(mc, refused, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  mc.jobFree(refused);

  // parentBatchOnly: the parent takes BATCHJOB only; a child is unaffected.
  control.setParentBatchOnly(true);
  QDMI_Device_Job parentJob = nullptr;
  QDMI_Device_Job member = nullptr;
  QDMI_Device_Job batch = nullptr;
  ASSERT_EQ(mc.createJob(parent, &parentJob), QDMI_SUCCESS); // job 2
  EXPECT_EQ(setFormat(mc, parentJob, QDMI_PROGRAM_FORMAT_QASM2),
            QDMI_ERROR_NOTSUPPORTED);
  ASSERT_EQ(mc.createJob(child, &member), QDMI_SUCCESS); // job 3
  ASSERT_EQ(setFormat(mc, member, QDMI_PROGRAM_FORMAT_QASM2), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(mc, member, "x", 1), QDMI_SUCCESS);
  ASSERT_EQ(mc.createJob(parent, &batch), QDMI_SUCCESS); // job 4
  ASSERT_EQ(setFormat(mc, batch, QDMI_PROGRAM_FORMAT_BATCHJOB), QDMI_SUCCESS);
  ASSERT_EQ(setProgram(mc, batch, &member, sizeof(member)), QDMI_SUCCESS);

  // failBatches and SUBMIT_ACCEPTED: the batch runs and ends FAILED, its
  // member DONE, and the submit still returns the injected error.
  control.failBatches(true);
  control.inject(MC_OP_SUBMIT_ACCEPTED, kMulticoreAnyDetail,
                 kMulticoreTargetParent, 1, QDMI_ERROR_FATAL);
  EXPECT_EQ(mc.jobSubmit(batch), QDMI_ERROR_FATAL);
  QDMI_Job_Status status = QDMI_JOB_STATUS_CREATED;
  ASSERT_EQ(mc.jobCheck(batch, &status), QDMI_SUCCESS);
  EXPECT_EQ(status, QDMI_JOB_STATUS_FAILED);
  ASSERT_EQ(mc.jobCheck(member, &status), QDMI_SUCCESS);
  EXPECT_EQ(status, QDMI_JOB_STATUS_DONE);
  const auto events = control.events();
  EXPECT_EQ(countOf(events, "submit 4"), 1U);
  EXPECT_EQ(countOf(events, "format_set 1 9"), 1U);

  mc.jobFree(batch);
  mc.jobFree(member);
  mc.jobFree(parentJob);
  EXPECT_EQ(control.liveJobs(), 0U);
  mc.sessionFree(child);
  mc.sessionFree(parent);
}

} // namespace mqss::qdmi_driver::testing
