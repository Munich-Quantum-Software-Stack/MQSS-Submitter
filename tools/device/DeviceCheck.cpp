/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// A one-off manual diagnostic (see tools/device/CMakeLists.txt): talks to a
// QDMI Device directly through dlopen()/dlsym(), bypassing both this
// library's Driver/Device abstraction and the QDMI Driver interface
// entirely. Useful for isolating whether a problem lives in this library, in
// a Driver, or in the Device itself.
//
// A Device's exported symbols are prefixed with its own QDMI_DEVICE_PREFIX
// (e.g. "CXX_QDMI_device_initialize", not "QDMI_device_initialize") to avoid
// collisions when a Driver dlopen()s more than one. This mirrors the QDMI
// example Driver's own LOAD_SYMBOL technique
// (examples/driver/qdmi_example_driver.cpp) to resolve each symbol by hand.
//
// Usage: mqss_submitter_device_check [device-path] [device-prefix] [token]
//                                    [base-url] [payload-type]
// Every argument is optional and falls back to the CMake-configured example
// Device fixture (device-path, device-prefix), "device-check" (token), an
// empty value (base-url), or "qasm2" (payload-type) when omitted.
// payload-type selects which example circuit is submitted: "qasm2" (a Bell
// state in OpenQASM 2.0) or "qir" (the same Bell state as QIR base-profile
// text).

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <qdmi/device.h>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kDefaultDevicePath =
    MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PATH;
constexpr std::string_view kDefaultDevicePrefix =
    MQSS_SUBMITTER_DEVICE_CHECK_DEVICE_PREFIX;

constexpr std::string_view kPayloadQasm2 = R"(OPENQASM 2.0;
include "qelib1.inc";
qreg q[2];
creg c[2];
h q[0];
cx q[0],q[1];
measure q[0] -> c[0];
measure q[1] -> c[1];
)";

// The same Bell state as QIR base-profile text
// (QDMI_PROGRAM_FORMAT_QIRBASESTRING).
constexpr std::string_view kPayloadQir = R"(; ModuleID = 'bell-state'
source_filename = "bell-state"

%Qubit = type opaque
%Result = type opaque

define void @bell-state() #0 {
entry:
  call void @__quantum__rt__initialize(i8* null)
  call void @__quantum__qis__h__body(%Qubit* null)
  call void @__quantum__qis__cnot__body(%Qubit* null, %Qubit* inttoptr (i64 1 to %Qubit*))
  call void @__quantum__qis__mz__body(%Qubit* null, %Result* null)
  call void @__quantum__qis__mz__body(%Qubit* inttoptr (i64 1 to %Qubit*), %Result* inttoptr (i64 1 to %Result*))
  call void @__quantum__rt__array_record_output(i64 2, i8* null)
  call void @__quantum__rt__result_record_output(%Result* null, i8* null)
  call void @__quantum__rt__result_record_output(%Result* inttoptr (i64 1 to %Result*), i8* null)
  ret void
}

declare void @__quantum__rt__initialize(i8*)
declare void @__quantum__qis__h__body(%Qubit*)
declare void @__quantum__qis__cnot__body(%Qubit*, %Qubit*)
declare void @__quantum__qis__mz__body(%Qubit*, %Result* writeonly) #1
declare void @__quantum__rt__array_record_output(i64, i8*)
declare void @__quantum__rt__result_record_output(%Result*, i8*)

attributes #0 = { "entry_point" "num_required_qubits"="2" "num_required_results"="2" "output_labeling_schema" "qir_profiles"="custom" }
attributes #1 = { "irreversible" }

!llvm.module.flags = !{!0, !1, !2, !3}

!0 = !{i32 1, !"qir_major_version", i32 1}
!1 = !{i32 7, !"qir_minor_version", i32 0}
!2 = !{i32 1, !"dynamic_qubit_management", i1 false}
!3 = !{i32 1, !"dynamic_result_management", i1 false}
)";

struct PayloadChoice {
  std::string_view name;
  std::string_view payload;
  QDMI_Program_Format format;
};

constexpr std::array<PayloadChoice, 2> kPayloadChoices{{
    {"qasm2", kPayloadQasm2, QDMI_PROGRAM_FORMAT_QASM2},
    {"qir", kPayloadQir, QDMI_PROGRAM_FORMAT_QIRBASESTRING},
}};

constexpr size_t kShotsNum = 100;
constexpr size_t kWaitTimeoutSeconds = 0; // 0 means "wait forever"

[[noreturn]] void fail(const std::string &what) {
  std::fprintf(stderr, "%s\n", what.c_str());
  std::exit(EXIT_FAILURE);
}

const PayloadChoice &payloadChoiceFor(const std::string &payloadType) {
  for (const PayloadChoice &choice : kPayloadChoices) {
    if (choice.name == payloadType) {
      return choice;
    }
  }
  fail("unknown payload-type '" + payloadType + "': expected 'qasm2' or 'qir'");
}

void check(int status, std::string_view what) {
  if (status != QDMI_SUCCESS) {
    fail(std::string(what) + " failed: QDMI status " + std::to_string(status));
  }
}

template <typename Symbol>
Symbol loadSymbol(void *handle, std::string_view devicePrefix,
                  std::string_view name) {
  const std::string symbolName =
      std::string(devicePrefix) + "_QDMI_" + std::string(name);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  auto *symbol = reinterpret_cast<Symbol>(dlsym(handle, symbolName.c_str()));
  if (symbol == nullptr) {
    fail("missing symbol " + symbolName + ": " + dlerror());
  }
  return symbol;
}

std::string queryDeviceStringProperty(
    int (*queryDeviceProperty)(QDMI_Device_Session, QDMI_Device_Property,
                               size_t, void *, size_t *),
    QDMI_Device_Session session, QDMI_Device_Property property,
    std::string_view name) {
  size_t size = 0;
  check(queryDeviceProperty(session, property, 0, nullptr, &size), name);
  std::string value(size, '\0');
  check(queryDeviceProperty(session, property, size, value.data(), nullptr),
        name);
  if (!value.empty() && value.back() == '\0') {
    value.pop_back();
  }
  return value;
}

std::vector<void *> queryDeviceHandleListProperty(
    int (*queryDeviceProperty)(QDMI_Device_Session, QDMI_Device_Property,
                               size_t, void *, size_t *),
    QDMI_Device_Session session, QDMI_Device_Property property,
    std::string_view name) {
  size_t size = 0;
  check(queryDeviceProperty(session, property, 0, nullptr, &size), name);
  std::vector<void *> handles(size / sizeof(void *));
  if (!handles.empty()) {
    check(queryDeviceProperty(session, property, size, handles.data(), nullptr),
          name);
  }
  return handles;
}

std::string queryOperationStringProperty(
    int (*queryOperationProperty)(QDMI_Device_Session, QDMI_Operation, size_t,
                                  const QDMI_Site *, size_t, const double *,
                                  QDMI_Operation_Property, size_t, void *,
                                  size_t *),
    QDMI_Device_Session session, QDMI_Operation operation,
    QDMI_Operation_Property property, std::string_view name) {
  size_t size = 0;
  check(queryOperationProperty(session, operation, 0, nullptr, 0, nullptr,
                               property, 0, nullptr, &size),
        name);
  std::string value(size, '\0');
  check(queryOperationProperty(session, operation, 0, nullptr, 0, nullptr,
                               property, size, value.data(), nullptr),
        name);
  if (!value.empty() && value.back() == '\0') {
    value.pop_back();
  }
  return value;
}

std::vector<std::string> splitOnComma(const std::string &text) {
  std::vector<std::string> parts;
  size_t start = 0;
  for (size_t i = 0; i <= text.size(); ++i) {
    if (i == text.size() || text[i] == ',') {
      if (i > start) {
        parts.push_back(text.substr(start, i - start));
      }
      start = i + 1;
    }
  }
  return parts;
}

} // namespace

int main(int argc, char **argv) {
  if (argc > 6) {
    fail("usage: " + std::string(argv[0]) +
         " [device-path] [device-prefix] [token] [base-url] [payload-type]");
  }
  const std::string devicePath =
      argc > 1 ? argv[1] : std::string(kDefaultDevicePath);
  const std::string devicePrefix =
      argc > 2 ? argv[2] : std::string(kDefaultDevicePrefix);
  const std::string token = argc > 3 ? argv[3] : "device-check";
  const std::string baseUrl = argc > 4 ? argv[4] : "";
  const std::string payloadType = argc > 5 ? argv[5] : "qasm2";
  const PayloadChoice &payload = payloadChoiceFor(payloadType);

  void *handle = dlopen(devicePath.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (handle == nullptr) {
    fail("dlopen(" + devicePath + ") failed: " + dlerror());
  }

  auto *deviceInitialize =
      loadSymbol<int (*)()>(handle, devicePrefix, "device_initialize");
  auto *deviceFinalize =
      loadSymbol<int (*)()>(handle, devicePrefix, "device_finalize");
  auto *sessionAlloc = loadSymbol<int (*)(QDMI_Device_Session *)>(
      handle, devicePrefix, "device_session_alloc");
  auto *sessionSetParameter =
      loadSymbol<int (*)(QDMI_Device_Session, QDMI_Device_Session_Parameter,
                         size_t, const void *)>(handle, devicePrefix,
                                                "device_session_set_parameter");
  auto *sessionInit = loadSymbol<int (*)(QDMI_Device_Session)>(
      handle, devicePrefix, "device_session_init");
  auto *sessionFree = loadSymbol<void (*)(QDMI_Device_Session)>(
      handle, devicePrefix, "device_session_free");
  auto *queryDeviceProperty = loadSymbol<int (*)(
      QDMI_Device_Session, QDMI_Device_Property, size_t, void *, size_t *)>(
      handle, devicePrefix, "device_session_query_device_property");
  auto *queryOperationProperty = loadSymbol<int (*)(
      QDMI_Device_Session, QDMI_Operation, size_t, const QDMI_Site *, size_t,
      const double *, QDMI_Operation_Property, size_t, void *, size_t *)>(
      handle, devicePrefix, "device_session_query_operation_property");
  auto *createJob = loadSymbol<int (*)(QDMI_Device_Session, QDMI_Device_Job *)>(
      handle, devicePrefix, "device_session_create_device_job");
  auto *setJobParameter = loadSymbol<int (*)(
      QDMI_Device_Job, QDMI_Device_Job_Parameter, size_t, const void *)>(
      handle, devicePrefix, "device_job_set_parameter");
  auto *submitJob = loadSymbol<int (*)(QDMI_Device_Job)>(handle, devicePrefix,
                                                         "device_job_submit");
  auto *waitJob = loadSymbol<int (*)(QDMI_Device_Job, size_t)>(
      handle, devicePrefix, "device_job_wait");
  auto *getResults = loadSymbol<int (*)(QDMI_Device_Job, QDMI_Job_Result,
                                        size_t, void *, size_t *)>(
      handle, devicePrefix, "device_job_get_results");
  auto *freeJob = loadSymbol<void (*)(QDMI_Device_Job)>(handle, devicePrefix,
                                                        "device_job_free");

  check(deviceInitialize(), "device_initialize");

  QDMI_Device_Session session = nullptr;
  check(sessionAlloc(&session), "device_session_alloc");
  if (!token.empty()) {
    check(sessionSetParameter(session, QDMI_DEVICE_SESSION_PARAMETER_TOKEN,
                              token.size() + 1, token.data()),
          "device_session_set_parameter(TOKEN)");
  }
  if (!baseUrl.empty()) {
    check(sessionSetParameter(session, QDMI_DEVICE_SESSION_PARAMETER_BASEURL,
                              baseUrl.size() + 1, baseUrl.data()),
          "device_session_set_parameter(BASEURL)");
  }
  check(sessionInit(session), "device_session_init");

  std::printf("Device name:    %s\n",
              queryDeviceStringProperty(queryDeviceProperty, session,
                                        QDMI_DEVICE_PROPERTY_NAME,
                                        "device name")
                  .c_str());
  std::printf("Device version: %s\n",
              queryDeviceStringProperty(queryDeviceProperty, session,
                                        QDMI_DEVICE_PROPERTY_VERSION,
                                        "device version")
                  .c_str());
  std::printf("Library version: %s\n",
              queryDeviceStringProperty(queryDeviceProperty, session,
                                        QDMI_DEVICE_PROPERTY_LIBRARYVERSION,
                                        "library version")
                  .c_str());

  size_t qubitsNum = 0;
  check(queryDeviceProperty(session, QDMI_DEVICE_PROPERTY_QUBITSNUM,
                            sizeof(qubitsNum), &qubitsNum, nullptr),
        "device qubits count");
  std::printf("Qubits:         %zu\n", qubitsNum);

  const std::vector<void *> rawOperations = queryDeviceHandleListProperty(
      queryDeviceProperty, session, QDMI_DEVICE_PROPERTY_OPERATIONS,
      "device operations");
  std::printf("Operations (%zu):", rawOperations.size());
  for (void *rawOperation : rawOperations) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto operation = reinterpret_cast<QDMI_Operation>(rawOperation);
    std::printf(" %s", queryOperationStringProperty(
                           queryOperationProperty, session, operation,
                           QDMI_OPERATION_PROPERTY_NAME, "operation name")
                           .c_str());
  }
  std::printf("\n");

  QDMI_Device_Job job = nullptr;
  check(createJob(session, &job), "device_session_create_device_job");

  std::printf("Payload type:   %.*s\n", static_cast<int>(payload.name.size()),
              payload.name.data());
  std::printf("Payload format: %d, %zu bytes, %zu shots\n", payload.format,
              payload.payload.size(), kShotsNum);
  std::printf("Payload:\n%s\n", payload.payload.data());
  check(setJobParameter(job, QDMI_DEVICE_JOB_PARAMETER_PROGRAMFORMAT,
                        sizeof(payload.format), &payload.format),
        "job PROGRAMFORMAT parameter");
  check(setJobParameter(job, QDMI_DEVICE_JOB_PARAMETER_PROGRAM,
                        payload.payload.size() + 1, payload.payload.data()),
        "job PROGRAM parameter");
  check(setJobParameter(job, QDMI_DEVICE_JOB_PARAMETER_SHOTSNUM,
                        sizeof(kShotsNum), &kShotsNum),
        "job SHOTSNUM parameter");

  check(submitJob(job), "device_job_submit");
  check(waitJob(job, kWaitTimeoutSeconds), "device_job_wait");

  size_t keysSize = 0;
  check(getResults(job, QDMI_JOB_RESULT_HIST_KEYS, 0, nullptr, &keysSize),
        "histogram keys size");
  std::string keys(keysSize, '\0');
  if (keysSize > 0) {
    check(getResults(job, QDMI_JOB_RESULT_HIST_KEYS, keysSize, keys.data(),
                     nullptr),
          "histogram keys");
    if (keys.back() == '\0') {
      keys.pop_back();
    }
  }

  size_t valuesSize = 0;
  check(getResults(job, QDMI_JOB_RESULT_HIST_VALUES, 0, nullptr, &valuesSize),
        "histogram values size");
  std::vector<size_t> values(valuesSize / sizeof(size_t));
  if (valuesSize > 0) {
    check(getResults(job, QDMI_JOB_RESULT_HIST_VALUES, valuesSize,
                     values.data(), nullptr),
          "histogram values");
  }

  const std::vector<std::string> keyList = splitOnComma(keys);
  std::printf("Counts (%zu shots, %zu distinct outcomes):\n", kShotsNum,
              keyList.size());
  for (size_t i = 0; i < keyList.size(); ++i) {
    std::printf("  %s: %zu\n", keyList[i].c_str(), values.at(i));
  }

  freeJob(job);
  sessionFree(session);
  check(deviceFinalize(), "device_finalize");
  dlclose(handle);
  return EXIT_SUCCESS;
}
