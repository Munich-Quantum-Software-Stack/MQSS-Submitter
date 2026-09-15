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
//                                    [base-url]
// Every argument is optional and falls back to the CMake-configured example
// Device fixture (device-path, device-prefix), "device-check" (token), or an
// empty value (base-url) when omitted.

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

constexpr std::string_view kPayload = R"(OPENQASM 2.0;
include "qelib1.inc";
qreg q[2];
creg c[2];
h q[0];
cx q[0],q[1];
measure q[0] -> c[0];
measure q[1] -> c[1];
)";

constexpr QDMI_Program_Format kPayloadFormat = QDMI_PROGRAM_FORMAT_QASM2;
constexpr size_t kShotsNum = 100;
constexpr size_t kWaitTimeoutSeconds = 30;

[[noreturn]] void fail(const std::string &what) {
  std::fprintf(stderr, "%s\n", what.c_str());
  std::exit(EXIT_FAILURE);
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
  if (argc > 5) {
    fail("usage: " + std::string(argv[0]) +
         " [device-path] [device-prefix] [token] [base-url]");
  }
  const std::string devicePath =
      argc > 1 ? argv[1] : std::string(kDefaultDevicePath);
  const std::string devicePrefix =
      argc > 2 ? argv[2] : std::string(kDefaultDevicePrefix);
  const std::string token = argc > 3 ? argv[3] : "device-check";
  const std::string baseUrl = argc > 4 ? argv[4] : "";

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
                              token.size(), token.data()),
          "device_session_set_parameter(TOKEN)");
  }
  if (!baseUrl.empty()) {
    check(sessionSetParameter(session, QDMI_DEVICE_SESSION_PARAMETER_BASEURL,
                              baseUrl.size(), baseUrl.data()),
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

  std::printf("Payload format: %d, %zu bytes, %zu shots\n", kPayloadFormat,
              kPayload.size(), kShotsNum);
  std::printf("Payload:\n%s\n", kPayload.data());
  check(setJobParameter(job, QDMI_DEVICE_JOB_PARAMETER_PROGRAMFORMAT,
                        sizeof(kPayloadFormat), &kPayloadFormat),
        "job PROGRAMFORMAT parameter");
  check(setJobParameter(job, QDMI_DEVICE_JOB_PARAMETER_PROGRAM, kPayload.size(),
                        kPayload.data()),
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
