/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <gtest/gtest.h>
#include <internal/Bootstrap.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Version.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mqss::submitter::Error;
using mqss::submitter::ErrorCode;
using mqss::submitter::SpecVersion;
using mqss::submitter::internal::BootstrapResult;
using mqss::submitter::internal::establishSpecVersion;
using mqss::submitter::internal::SymbolResolver;

// A minimal stand-in for a loaded QDMI Driver library: exposes exactly
// the frozen bootstrap subset (plus the QDMI_driver_init/shutdown
// convention) as plain C-style function pointers, so the version
// identification logic can be exercised without any real `dlopen`.
struct FakeDriver {
  std::string libraryVersion = "1.3.3";
  std::size_t deviceCount = 1;
  bool hasSessionAlloc = true;
  bool hasSessionSetParameter = true;
  bool hasSessionInit = true;
  bool hasSessionQuerySessionProperty = true;
  bool hasDeviceQueryDeviceProperty = true;
  bool hasSessionFree = true;
  bool hasDriverInit = true;
  bool hasDriverShutdown = true;
  bool sessionSetParameterShouldFail = false;
  int sessionInitStatus = 0;
  int devicesQueryStatus = 0;
  std::size_t devicesByteSizeOverride = 0; // 0: deviceCount * sizeof(void*)
  int sessionFreeCallCount = 0;
};

// QDMI's client interface threads no user-data pointer through any call, so
// a real Driver's own implementation must rely on process-wide state; this
// fake mirrors that shape by keeping the single currently-resolved
// FakeDriver here rather than plumbing it explicitly.
FakeDriver *activeFakeDriver = nullptr;

extern "C" {

int fakeSessionAlloc(void **session) {
  static int sessionMarker = 0;
  *session = &sessionMarker;
  return 0;
}

int fakeSessionSetParameter(void * /*session*/, int /*param*/,
                            std::size_t /*size*/, const void * /*value*/) {
  return activeFakeDriver->sessionSetParameterShouldFail ? 1 : 0;
}

int fakeSessionInit(void * /*session*/) {
  return activeFakeDriver->sessionInitStatus;
}

void fakeSessionFree(void * /*session*/) {
  ++activeFakeDriver->sessionFreeCallCount;
}

int fakeSessionQuerySessionProperty(void * /*session*/, int /*prop*/,
                                    std::size_t size, void *value,
                                    std::size_t *sizeRet) {
  static int deviceMarker = 0;
  if (activeFakeDriver->devicesQueryStatus < 0) {
    return activeFakeDriver->devicesQueryStatus;
  }
  const std::size_t deviceCount = activeFakeDriver->deviceCount;
  const std::size_t byteSize = activeFakeDriver->devicesByteSizeOverride != 0
                                   ? activeFakeDriver->devicesByteSizeOverride
                                   : deviceCount * sizeof(void *);
  if (sizeRet != nullptr) {
    *sizeRet = byteSize;
  }
  if (value != nullptr) {
    std::vector<void *> devices(deviceCount, &deviceMarker);
    std::memcpy(value, devices.data(),
                std::min(size, deviceCount * sizeof(void *)));
  }
  return 0;
}

int fakeDeviceQueryDeviceProperty(void * /*device*/, int /*prop*/,
                                  std::size_t size, void *value,
                                  std::size_t *sizeRet) {
  const std::string &version = activeFakeDriver->libraryVersion;
  const std::size_t byteSize = version.size() + 1;
  if (sizeRet != nullptr) {
    *sizeRet = byteSize;
  }
  if (value != nullptr) {
    std::memcpy(value, version.c_str(), std::min(size, byteSize));
  }
  return 0;
}

int fakeDriverInit() { return 0; }
int fakeDriverShutdown() { return 0; }

} // extern "C"

SymbolResolver makeResolver(FakeDriver &driver) {
  activeFakeDriver = &driver;
  return [&driver](std::string_view name) -> void * {
    if (name == "QDMI_session_alloc") {
      return driver.hasSessionAlloc
                 ? reinterpret_cast<void *>(&fakeSessionAlloc) // NOLINT
                 : nullptr;
    }
    if (name == "QDMI_session_set_parameter") {
      return driver.hasSessionSetParameter
                 ? reinterpret_cast<void *>(&fakeSessionSetParameter) // NOLINT
                 : nullptr;
    }
    if (name == "QDMI_session_init") {
      return driver.hasSessionInit
                 ? reinterpret_cast<void *>(&fakeSessionInit) // NOLINT
                 : nullptr;
    }
    if (name == "QDMI_session_query_session_property") {
      return driver.hasSessionQuerySessionProperty
                 ? reinterpret_cast<void *>( // NOLINT
                       &fakeSessionQuerySessionProperty)
                 : nullptr;
    }
    if (name == "QDMI_device_query_device_property") {
      return driver.hasDeviceQueryDeviceProperty
                 ? reinterpret_cast<void *>( // NOLINT
                       &fakeDeviceQueryDeviceProperty)
                 : nullptr;
    }
    if (name == "QDMI_session_free") {
      return driver.hasSessionFree
                 ? reinterpret_cast<void *>(&fakeSessionFree) // NOLINT
                 : nullptr;
    }
    if (name == "QDMI_driver_init") {
      return driver.hasDriverInit
                 ? reinterpret_cast<void *>(&fakeDriverInit) // NOLINT
                 : nullptr;
    }
    if (name == "QDMI_driver_shutdown") {
      return driver.hasDriverShutdown
                 ? reinterpret_cast<void *>(&fakeDriverShutdown) // NOLINT
                 : nullptr;
    }
    return nullptr;
  };
}

TEST(SpecVersionBootstrap, WellFormedVersionMatchesExactlyOneSupportedVersion) {
  FakeDriver driver{.libraryVersion = "1.3.3"};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->version, (SpecVersion{1, 3, 3}));
}

// The Session established while identifying the Spec Version
// is not thrown away -- the caller (DriverImpl) reuses it for the
// Driver's whole lifetime and is responsible for eventually freeing it via
// the resolved `sessionFree`, which establishSpecVersion itself must not
// call on the success path.
TEST(SpecVersionBootstrap, SuccessReturnsTheLiveSessionAndItsFreeFunction) {
  FakeDriver driver{.libraryVersion = "1.3.3"};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_TRUE(result.has_value());
  EXPECT_NE(result->session, nullptr);
  ASSERT_NE(result->sessionFree, nullptr);
  EXPECT_EQ(driver.sessionFreeCallCount, 0);
  result->sessionFree(result->session);
  EXPECT_EQ(driver.sessionFreeCallCount, 1);
}

TEST(SpecVersionBootstrap, MissingSessionFreeIsRefusedNamingIt) {
  FakeDriver driver{.hasSessionFree = false};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotFound);
  EXPECT_NE(result.error().message().find("QDMI_session_free"),
            std::string::npos);
}

// Some real Drivers (unlike this fake), such as the v1.3.3 example Driver,
// refuse `QDMI_session_init` unless a token -- possibly empty -- was set
// first. Session establishment must fail cleanly, freeing the session it
// already allocated, if that call fails.
TEST(SpecVersionBootstrap, SessionSetParameterFailureIsRefusedAndFreesSession) {
  FakeDriver driver{.sessionSetParameterShouldFail = true};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::Fatal);
  EXPECT_EQ(driver.sessionFreeCallCount, 1);
}

TEST(SpecVersionBootstrap, UnsupportedVersionRefusalFreesTheSession) {
  FakeDriver driver{.libraryVersion = "2.0.0"};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(driver.sessionFreeCallCount, 1);
}

TEST(SpecVersionBootstrap, UnparsableVersionStringIsRefused) {
  FakeDriver driver{.libraryVersion = "not-a-version"};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(result.error().message().find("not-a-version"), std::string::npos);
}

TEST(SpecVersionBootstrap, ParsableButUnsupportedVersionIsRefused) {
  FakeDriver driver{.libraryVersion = "2.0.0"};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotSupported);
  EXPECT_NE(result.error().message().find("2.0.0"), std::string::npos);
}

TEST(SpecVersionBootstrap, MissingMandatedSymbolIsRefusedNamingIt) {
  FakeDriver driver{.hasDeviceQueryDeviceProperty = false};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotFound);
  EXPECT_NE(result.error().message().find("QDMI_device_query_device_property"),
            std::string::npos);
}

TEST(SpecVersionBootstrap, DriverLifecycleHooksAbsentIsRecordedButNotARefusal) {
  FakeDriver driver{.hasDriverInit = false, .hasDriverShutdown = false};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_TRUE(result.has_value());
  EXPECT_FALSE(result->hasDriverLifecycleHooks);
}

TEST(SpecVersionBootstrap, DriverLifecycleHooksPresentIsRecorded) {
  FakeDriver driver{.hasDriverInit = true, .hasDriverShutdown = true};

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_TRUE(result.has_value());
  EXPECT_TRUE(result->hasDriverLifecycleHooks);
}

TEST(SpecVersionBootstrap, MatchingVersionAssertionSucceeds) {
  FakeDriver driver{.libraryVersion = "1.3.3"};

  const auto result =
      establishSpecVersion(makeResolver(driver), SpecVersion{1, 3, 3});

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->version, (SpecVersion{1, 3, 3}));
}

TEST(SpecVersionBootstrap, DisagreeingVersionAssertionIsRefusedNamingBoth) {
  FakeDriver driver{.libraryVersion = "1.3.3"};

  const auto result =
      establishSpecVersion(makeResolver(driver), SpecVersion{1, 2, 0});

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
  EXPECT_NE(result.error().message().find("1.2.0"), std::string::npos);
  EXPECT_NE(result.error().message().find("1.3.3"), std::string::npos);
}

TEST(SpecVersionBootstrap, OverflowingVersionComponentIsRefusedNotWrapped) {
  FakeDriver driver;
  // 4294967297 == 2^32 + 1: without an overflow check it wraps to 1 and the
  // string would match 1.3.3 exactly.
  driver.libraryVersion = "4294967297.3.3";

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(driver.sessionFreeCallCount, 1);
}

TEST(SpecVersionBootstrap, LargestUint32ComponentParsesAndIsUnsupported) {
  FakeDriver driver;
  driver.libraryVersion = "4294967295.3.3";

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotSupported);
}

TEST(SpecVersionBootstrap, SessionInitWarningCountsAsSuccess) {
  FakeDriver driver;
  driver.sessionInitStatus = 1; // QDMI_WARN_GENERAL

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->version, (SpecVersion{1, 3, 3}));
  EXPECT_EQ(driver.sessionFreeCallCount, 0);
}

TEST(SpecVersionBootstrap, SessionInitFailureIsMappedToItsErrorCode) {
  const std::vector<std::pair<int, ErrorCode>> cases{
      {-9, ErrorCode::NotSupported},
      {-8, ErrorCode::PermissionDenied},
      {-1, ErrorCode::Fatal},
  };
  for (const auto &[status, code] : cases) {
    FakeDriver driver;
    driver.sessionInitStatus = status;

    const auto result = establishSpecVersion(makeResolver(driver));

    ASSERT_FALSE(result.has_value()) << status;
    EXPECT_EQ(result.error().code(), code) << status;
    EXPECT_EQ(driver.sessionFreeCallCount, 1) << status;
  }
}

TEST(SpecVersionBootstrap, MalformedDevicesSizeFailsTheLoadAndFreesSession) {
  FakeDriver driver;
  driver.devicesByteSizeOverride = sizeof(void *) + 1;

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::Fatal);
  EXPECT_EQ(driver.sessionFreeCallCount, 1);
}

TEST(SpecVersionBootstrap, FailingDevicesQueryKeepsItsErrorCode) {
  FakeDriver driver;
  driver.devicesQueryStatus = -8;

  const auto result = establishSpecVersion(makeResolver(driver));

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::PermissionDenied);
  EXPECT_EQ(driver.sessionFreeCallCount, 1);
}

} // namespace
