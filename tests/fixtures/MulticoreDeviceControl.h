/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#pragma once

// Control interface of tests/fixtures/MulticoreDevice.cpp: a device library
// with prefix MC, Parent Device "mc", and Child Devices "mc-core-0" and
// "mc-core-1". A test dlopen()s the fixture by the same path its config line
// uses, which yields the handle the Driver will get. It sets controls before
// QDMI_driver_init and reads the recordings afterwards; the reset function
// clears everything.

#include <cstddef>

// Operations `inject` can target.
enum MulticoreOp : int {
  MC_OP_INITIALIZE = 0,
  MC_OP_FINALIZE = 1,
  MC_OP_SESSION_ALLOC = 2,
  MC_OP_SESSION_SET_PARAMETER = 3,
  MC_OP_SESSION_INIT = 4,
  MC_OP_QUERY_DEVICE_PROPERTY = 5,
  MC_OP_CREATE_JOB = 6,
  MC_OP_SET_PROGRAM = 7,
  MC_OP_SUBMIT = 8,
  // `detail` is the QDMI_Device_Job_Property queried.
  MC_OP_QUERY_JOB_PROPERTY = 9,
  // `detail` is the QDMI_Program_Format being set.
  MC_OP_SET_FORMAT = 10,
  // A submit the device accepted: the Job has changed state and the event is
  // recorded, then `status` is returned -- even a negative one.
  MC_OP_SUBMIT_ACCEPTED = 11,
};

// `target` of `inject`: any call, the parent's session, or a child's session
// by core index (0 or 1). Initialize, finalize, and session alloc have no
// session yet, so only kMulticoreTargetAny matches them.
constexpr int kMulticoreTargetAny = -2;
constexpr int kMulticoreTargetParent = -1;
// `detail` of `inject`: a device property (MC_OP_QUERY_DEVICE_PROPERTY) or a
// session parameter (MC_OP_SESSION_SET_PARAMETER), or any.
constexpr int kMulticoreAnyDetail = -1;

// What the parent answers for QDMI_DEVICE_PROPERTY_CHILDDEVICES.
enum MulticoreChildDevicesMode : int {
  MC_CHILDREN_NORMAL = 0,          // [core0, core1]
  MC_CHILDREN_NOT_SUPPORTED = 1,   // QDMI_ERROR_NOTSUPPORTED
  MC_CHILDREN_EMPTY = 2,           // success, size 0
  MC_CHILDREN_BAD_SIZE = 3,        // size is not a multiple of the handle size
  MC_CHILDREN_NULL_HANDLE = 4,     // [core0, NULL]
  MC_CHILDREN_REPEATED_HANDLE = 5, // [core0, core0]
  MC_CHILDREN_SIZE_CHANGES = 6,    // the value call reports one handle's size
  MC_CHILDREN_HUGE_SIZE = 7,       // the size call reports ~SIZE_MAX bytes
};

extern "C" {
void mqss_test_multicore_device_reset();
// Makes the `nth` matching call (1-based, counted from reset) of `op` return
// `status`. A negative status makes the call fail without effect; a status of
// zero or more lets it do its work and then return `status` (for warnings).
void mqss_test_multicore_device_inject(int op, int detail, int target, int nth,
                                       int status);
// The exact bytes LIBRARYVERSION answers (default: the Spec Version and NUL).
void mqss_test_multicore_device_set_library_version(const char *bytes,
                                                    std::size_t size);
void mqss_test_multicore_device_set_child_devices_mode(int mode);
std::size_t mqss_test_multicore_device_event_count();
const char *mqss_test_multicore_device_event(std::size_t index);
// Sessions allocated since reset; their ids are 1..count.
std::size_t mqss_test_multicore_device_session_count();
// -1 for a parent session, the core index for a child, -2 for an unknown id.
int mqss_test_multicore_device_session_core(int session);
// The string a session parameter was set to, or NULL.
const char *mqss_test_multicore_device_session_parameter(int session,
                                                         int param);
std::size_t mqss_test_multicore_device_live_sessions();
// While on, job_free frees the Job and then throws std::runtime_error: a
// misbehaving device library, for the Driver's cleanup paths.
void mqss_test_multicore_device_throw_on_job_free(int enabled);
// While on, a child's non-batch Job cannot be submitted directly:
// QDMI_ERROR_PERMISSIONDENIED.
void mqss_test_multicore_device_set_batch_only(int enabled);
// While on, an empty PROGRAM is accepted for a BATCHJOB Job.
void mqss_test_multicore_device_set_accept_empty_batch(int enabled);
// While on, a submitted batch and its members stay RUNNING and wait() times
// out; turning it off lets them finish on the next check or wait.
void mqss_test_multicore_device_hold_batches(int hold);
void mqss_test_multicore_device_set_parent_batch_only(int enabled);
void mqss_test_multicore_device_fail_batches(int enabled);
std::size_t mqss_test_multicore_device_live_jobs();
// The core of a device Job's session (-1 for the parent), -2 if unknown.
int mqss_test_multicore_device_job_core(int job);
// Every batch list the fixture accepted, in order: the batch Job's id and its
// members' ids.
std::size_t mqss_test_multicore_device_batch_count();
int mqss_test_multicore_device_batch_owner(std::size_t batch);
std::size_t mqss_test_multicore_device_batch_size(std::size_t batch);
int mqss_test_multicore_device_batch_member(std::size_t batch,
                                            std::size_t index);
}
