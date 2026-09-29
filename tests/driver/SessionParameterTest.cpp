/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// QDMI_session_alloc, QDMI_session_set_parameter's check order, DEVICES before
// session_init, and QDMI_session_free.

#include "DriverTestSupport.h"

#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <qdmi/client.h>
#include <stdexcept>
#include <string>

namespace mqss::qdmi_driver::testing {
namespace {

const std::string Multicore = MQSS_TEST_MULTICORE_PATH;

TEST(SessionAlloc, BeforeDriverInitIsBadState) {
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  QDMI_Session session = nullptr;
  EXPECT_EQ(driver.api().sessionAlloc(&session), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(session, nullptr);
}

TEST(SessionAlloc, NullOutParameterIsInvalidArgument) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  EXPECT_EQ(driver.api().sessionAlloc(nullptr), QDMI_ERROR_INVALIDARGUMENT);
}

TEST(SessionAlloc, AfterShutdownIsBadStateAndInitAgainWorks) {
  const MulticoreControl mc;
  const TempConfig config(configLine(Multicore, "MC"));
  DriverUnderTest driver(MQSS_TEST_DRIVER_PATH, config);
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  {
    const ClientSession session(driver.api());
    ASSERT_EQ(driver.shutdown(), QDMI_SUCCESS);
    QDMI_Session other = nullptr;
    EXPECT_EQ(driver.api().sessionAlloc(&other), QDMI_ERROR_BADSTATE);
  } // frees a session the Driver already freed: ignored
  ASSERT_EQ(driver.init(), QDMI_SUCCESS);
  const ClientSession session(driver.api());
  EXPECT_NE(session.get(), nullptr);
}

class SessionSetParameter : public ::testing::Test {
protected:
  SessionSetParameter()
      : config_(configLine(Multicore, "MC")),
        driver_(MQSS_TEST_DRIVER_PATH, config_) {
    if (driver_.init() != QDMI_SUCCESS) {
      throw std::runtime_error("QDMI_driver_init failed");
    }
    session_.emplace(driver_.api());
  }

  int set(QDMI_Session_Parameter param, std::size_t size,
          const void *value) const {
    return driver_.api().sessionSetParameter(session_->get(), param, size,
                                             value);
  }

  const MulticoreControl mc_;
  const TempConfig config_;
  DriverUnderTest driver_;
  std::optional<ClientSession> session_;
};

TEST_F(SessionSetParameter, NullSessionIsInvalidArgument) {
  EXPECT_EQ(driver_.api().sessionSetParameter(
                nullptr, QDMI_SESSION_PARAMETER_TOKEN, 2, "t"),
            QDMI_ERROR_INVALIDARGUMENT);
}

TEST_F(SessionSetParameter, InvalidEnumeratorIsInvalidArgument) {
  for (const int param :
       {static_cast<int>(QDMI_SESSION_PARAMETER_MAX),
        static_cast<int>(QDMI_SESSION_PARAMETER_CUSTOM1) - 1,
        static_cast<int>(QDMI_SESSION_PARAMETER_CUSTOM5) + 1}) {
    EXPECT_EQ(set(static_cast<QDMI_Session_Parameter>(param), 2, "t"),
              QDMI_ERROR_INVALIDARGUMENT)
        << param;
    // Refused before a null value is treated as a support probe.
    EXPECT_EQ(set(static_cast<QDMI_Session_Parameter>(param), 0, nullptr),
              QDMI_ERROR_INVALIDARGUMENT)
        << param;
  }
}

TEST_F(SessionSetParameter, EveryParameterButTokenIsNotSupported) {
  for (const QDMI_Session_Parameter param :
       {QDMI_SESSION_PARAMETER_AUTHFILE, QDMI_SESSION_PARAMETER_AUTHURL,
        QDMI_SESSION_PARAMETER_USERNAME, QDMI_SESSION_PARAMETER_PASSWORD,
        QDMI_SESSION_PARAMETER_PROJECTID, QDMI_SESSION_PARAMETER_CUSTOM1,
        QDMI_SESSION_PARAMETER_CUSTOM5}) {
    EXPECT_EQ(set(param, 2, "x"), QDMI_ERROR_NOTSUPPORTED) << param;
    // Refused before a null value is treated as a support probe.
    EXPECT_EQ(set(param, 0, nullptr), QDMI_ERROR_NOTSUPPORTED) << param;
  }
}

TEST_F(SessionSetParameter, NullTokenIsASupportProbe) {
  EXPECT_EQ(set(QDMI_SESSION_PARAMETER_TOKEN, 0, nullptr), QDMI_SUCCESS);
  EXPECT_EQ(set(QDMI_SESSION_PARAMETER_TOKEN, 7, nullptr), QDMI_SUCCESS);
}

TEST_F(SessionSetParameter, TokenNeedsANulWithinSize) {
  EXPECT_EQ(set(QDMI_SESSION_PARAMETER_TOKEN, 0, "abc"),
            QDMI_ERROR_INVALIDARGUMENT);
  const std::array<char, 3> unterminated{'a', 'b', 'c'};
  EXPECT_EQ(set(QDMI_SESSION_PARAMETER_TOKEN, unterminated.size(),
                unterminated.data()),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(set(QDMI_SESSION_PARAMETER_TOKEN, 4, "abc"), QDMI_SUCCESS);
  EXPECT_EQ(set(QDMI_SESSION_PARAMETER_TOKEN, 1, ""), QDMI_SUCCESS);
}

TEST_F(SessionSetParameter, DevicesBeforeInitIsBadState) {
  std::size_t bytes = 0;
  EXPECT_EQ(
      driver_.api().sessionQuerySessionProperty(
          session_->get(), QDMI_SESSION_PROPERTY_DEVICES, 0, nullptr, &bytes),
      QDMI_ERROR_BADSTATE);
  EXPECT_EQ(
      driver_.api().sessionQuerySessionProperty(
          session_->get(), QDMI_SESSION_PROPERTY_CUSTOM1, 0, nullptr, &bytes),
      QDMI_ERROR_BADSTATE);
}

TEST_F(SessionSetParameter, InvalidSessionPropertyIsInvalidArgument) {
  std::size_t bytes = 0;
  EXPECT_EQ(driver_.api().sessionQuerySessionProperty(
                session_->get(), QDMI_SESSION_PROPERTY_MAX, 0, nullptr, &bytes),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(driver_.api().sessionQuerySessionProperty(
                nullptr, QDMI_SESSION_PROPERTY_DEVICES, 0, nullptr, &bytes),
            QDMI_ERROR_INVALIDARGUMENT);
}

TEST_F(SessionSetParameter, FreeIgnoresNullUnknownAndFreedSessions) {
  driver_.api().sessionFree(nullptr);
  int notASession = 0;
  driver_.api().sessionFree(reinterpret_cast<QDMI_Session>(&notASession));
  session_->free();
  // The second free of the same pointer finds nothing and does nothing.
  QDMI_Session again = nullptr;
  ASSERT_EQ(driver_.api().sessionAlloc(&again), QDMI_SUCCESS);
  driver_.api().sessionFree(again);
  driver_.api().sessionFree(again);
  EXPECT_EQ(notASession, 0);
}

} // namespace
} // namespace mqss::qdmi_driver::testing
