/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The six QDMI session parameters: settable through `Client::openDevice`'s
// `SessionConfig`, never leaked, and never exposed through a public `Session`
// type. The per-parameter passthrough tests use the InstrumentedDriver double
// (tests/fixtures/InstrumentedDriver.cpp) as a spy: the real example Driver
// accepts only TOKEN and refuses every other session parameter with
// QDMI_ERROR_NOTSUPPORTED, so it cannot confirm which enumerator reached
// QDMI_session_set_parameter. That same refusal is exactly what the
// "unsupported parameter" and credential-leak tests need, so those two use
// the real Driver instead.

#include "fixtures/ScopedQdmiConf.h"

#include <array>
#include <cstddef>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <generated/FixturePaths.h>
#include <gtest/gtest.h>
#include <mqss/submitter/Client.h>
#include <regex>
#include <string>

namespace {

using mqss::submitter::Client;
using mqss::submitter::ErrorCode;
using mqss::submitter::SessionConfig;
using mqss::submitter::testing::fixtures::kExampleDriverV133Path;
using mqss::submitter::testing::fixtures::kInstrumentedDriverPath;
using mqss::submitter::testing::fixtures::ScopedQdmiConf;

constexpr const char *kInstrumentedDeviceName = "Instrumented Fake Device";
constexpr const char *kRealDeviceName = "C++ Device with 5 qubits";

// QDMI_SESSION_PARAMETER_T's enumerators (TOKEN=0 .. PROJECTID=5), stable
// across every supported Spec Version -- mirrored here, not included from
// any vendored QDMI header, exactly like the fixture that observes them.
constexpr std::size_t kTokenIndex = 0;
constexpr std::size_t kAuthFileIndex = 1;
constexpr std::size_t kAuthUrlIndex = 2;
constexpr std::size_t kUsernameIndex = 3;
constexpr std::size_t kPasswordIndex = 4;
constexpr std::size_t kProjectIdIndex = 5;

// Layout-compatible mirror of InstrumentedDriver.cpp's private
// `SessionParameterSlot`, read across the dlopen boundary. Unlike the
// fixture's counters, it is not in InstrumentedScenario.h, so this copy must
// match the fixture's field order by hand.
struct SessionParameterSlot {
  bool wasSet;
  std::array<char, 256> value;
};

// Only meaningful while some reference keeps the instrumented Driver
// mapped; the caller must keep its Device (or Driver) handle alive across
// this call.
SessionParameterSlot instrumentedSessionParameter(std::size_t index) {
  void *handle =
      dlopen(kInstrumentedDriverPath, RTLD_NOW | RTLD_NOLOAD); // NOLINT
  if (handle == nullptr) {
    return SessionParameterSlot{};
  }
  using SessionParametersFn = const SessionParameterSlot *(*)();
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto getSessionParameters = reinterpret_cast<SessionParametersFn>(
      dlsym(handle, "mqss_test_instrumented_driver_session_parameters"));
  const SessionParameterSlot result = getSessionParameters()[index];
  dlclose(handle);
  return result;
}

TEST(SessionAuth,
     TokenIsPassedToQdmiSessionSetParameterWithTheCorrectEnumerator) {
  Client client;

  const auto device =
      client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName,
                        SessionConfig{.token = "token-value"}, {});

  ASSERT_TRUE(device.has_value());
  const auto slot = instrumentedSessionParameter(kTokenIndex);
  EXPECT_TRUE(slot.wasSet);
  EXPECT_STREQ(slot.value.data(), "token-value");
}

TEST(SessionAuth,
     AuthFileIsPassedToQdmiSessionSetParameterWithTheCorrectEnumerator) {
  Client client;

  const auto device =
      client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName,
                        SessionConfig{.authFile = "authfile-value"}, {});

  ASSERT_TRUE(device.has_value());
  const auto slot = instrumentedSessionParameter(kAuthFileIndex);
  EXPECT_TRUE(slot.wasSet);
  EXPECT_STREQ(slot.value.data(), "authfile-value");
}

TEST(SessionAuth,
     AuthUrlIsPassedToQdmiSessionSetParameterWithTheCorrectEnumerator) {
  Client client;

  const auto device =
      client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName,
                        SessionConfig{.authUrl = "authurl-value"}, {});

  ASSERT_TRUE(device.has_value());
  const auto slot = instrumentedSessionParameter(kAuthUrlIndex);
  EXPECT_TRUE(slot.wasSet);
  EXPECT_STREQ(slot.value.data(), "authurl-value");
}

TEST(SessionAuth,
     UsernameIsPassedToQdmiSessionSetParameterWithTheCorrectEnumerator) {
  Client client;

  const auto device =
      client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName,
                        SessionConfig{.username = "username-value"}, {});

  ASSERT_TRUE(device.has_value());
  const auto slot = instrumentedSessionParameter(kUsernameIndex);
  EXPECT_TRUE(slot.wasSet);
  EXPECT_STREQ(slot.value.data(), "username-value");
}

TEST(SessionAuth,
     PasswordIsPassedToQdmiSessionSetParameterWithTheCorrectEnumerator) {
  Client client;

  const auto device =
      client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName,
                        SessionConfig{.password = "password-value"}, {});

  ASSERT_TRUE(device.has_value());
  const auto slot = instrumentedSessionParameter(kPasswordIndex);
  EXPECT_TRUE(slot.wasSet);
  EXPECT_STREQ(slot.value.data(), "password-value");
}

TEST(SessionAuth,
     ProjectIdIsPassedToQdmiSessionSetParameterWithTheCorrectEnumerator) {
  Client client;

  const auto device =
      client.openDevice(kInstrumentedDriverPath, kInstrumentedDeviceName,
                        SessionConfig{.projectId = "projectid-value"}, {});

  ASSERT_TRUE(device.has_value());
  const auto slot = instrumentedSessionParameter(kProjectIdIndex);
  EXPECT_TRUE(slot.wasSet);
  EXPECT_STREQ(slot.value.data(), "projectid-value");
}

// TOKEN is always set (defaulting to empty) so Drivers that require one
// before QDMI_session_init still work; the other five must stay untouched
// when the caller supplies none of them, since the real Driver -- unlike
// this spy -- refuses any of them outright even as a no-op probe.
TEST(SessionAuth, ParametersTheCallerDidNotSupplyAreNeverSetOnTheSession) {
  Client client;

  const auto device = client.openDevice(kInstrumentedDriverPath,
                                        kInstrumentedDeviceName, {}, {});

  ASSERT_TRUE(device.has_value());
  EXPECT_TRUE(instrumentedSessionParameter(kTokenIndex).wasSet);
  EXPECT_FALSE(instrumentedSessionParameter(kAuthFileIndex).wasSet);
  EXPECT_FALSE(instrumentedSessionParameter(kAuthUrlIndex).wasSet);
  EXPECT_FALSE(instrumentedSessionParameter(kUsernameIndex).wasSet);
  EXPECT_FALSE(instrumentedSessionParameter(kPasswordIndex).wasSet);
  EXPECT_FALSE(instrumentedSessionParameter(kProjectIdIndex).wasSet);
}

// The real example Driver accepts only TOKEN and refuses every other
// session parameter with QDMI_ERROR_NOTSUPPORTED (examples/driver's
// QDMI_session_set_parameter); that refusal must surface as a specific
// ErrorCode naming the parameter, not be silently dropped.
TEST(SessionAuth,
     SettingAParameterTheDriverRefusesIsRefusedWithNotSupportedNamingIt) {
  const ScopedQdmiConf scopedConf;
  Client client;

  const auto result =
      client.openDevice(kExampleDriverV133Path, kRealDeviceName,
                        SessionConfig{.authFile = "some/path"}, {});

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotSupported);
  EXPECT_NE(result.error().message().find("AUTHFILE"), std::string::npos);
}

// Adversarial credential-leak regression guard: TOKEN is accepted
// by the real Driver, PASSWORD is refused (QDMI_ERROR_NOTSUPPORTED), so
// openDevice fails -- but neither sentinel value may appear in the
// resulting Error's message or anywhere in this process's captured
// stdout/stderr.
TEST(SessionAuth, CredentialsNeverAppearInTheErrorOrAnyCapturedOutput) {
  constexpr const char *kSentinelToken = "sentinel-token-Xk9qP2";
  constexpr const char *kSentinelPassword = "sentinel-password-Zr7mN4";
  const ScopedQdmiConf scopedConf;
  Client client;

  testing::internal::CaptureStdout();
  testing::internal::CaptureStderr();
  const auto result = client.openDevice(
      kExampleDriverV133Path, kRealDeviceName,
      SessionConfig{.token = kSentinelToken, .password = kSentinelPassword},
      {});
  const std::string capturedStdout = testing::internal::GetCapturedStdout();
  const std::string capturedStderr = testing::internal::GetCapturedStderr();

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotSupported);
  EXPECT_EQ(result.error().message().find(kSentinelToken), std::string::npos);
  EXPECT_EQ(result.error().message().find(kSentinelPassword),
            std::string::npos);
  EXPECT_EQ(capturedStdout.find(kSentinelToken), std::string::npos);
  EXPECT_EQ(capturedStdout.find(kSentinelPassword), std::string::npos);
  EXPECT_EQ(capturedStderr.find(kSentinelToken), std::string::npos);
  EXPECT_EQ(capturedStderr.find(kSentinelPassword), std::string::npos);
}

// The Session is allocated and initialized internally, one per
// loaded Driver, and must never become a type a caller can obtain -- a
// structural check on the installable public headers themselves, not just
// on this library's current behavior.
TEST(SessionAuth, NoPublicHeaderDeclaresOrExposesASessionType) {
  const std::filesystem::path publicIncludeDir =
      MQSS_SUBMITTER_PUBLIC_INCLUDE_DIR;
  ASSERT_TRUE(std::filesystem::exists(publicIncludeDir));
  const std::regex sessionWord(R"(\bSession\b)");

  for (const auto &entry :
       std::filesystem::recursive_directory_iterator(publicIncludeDir)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    std::ifstream file(entry.path());
    const std::string contents((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());
    EXPECT_FALSE(std::regex_search(contents, sessionWord))
        << "public header " << entry.path()
        << " must not declare or expose a Session type";
  }
}

} // namespace
