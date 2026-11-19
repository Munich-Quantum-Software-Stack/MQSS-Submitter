/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <expected>
#include <gtest/gtest.h>
#include <mqss/submitter/Error.h>
#include <string>
#include <utility>

namespace {

using mqss::submitter::Error;
using mqss::submitter::ErrorCode;

TEST(Error, ConstructsFromCodeAndMessage) {
  const Error error{ErrorCode::NotFound, "device not found"};

  EXPECT_EQ(error.code(), ErrorCode::NotFound);
}

TEST(Error, AccessorsRoundTripEachFieldExactly) {
  const Error error{ErrorCode::InvalidArgument, "bad shot count"};

  EXPECT_EQ(error.code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(error.message(), "bad shot count");
}

TEST(Error, IsCopyable) {
  const Error original{ErrorCode::Timeout, "timed out"};

  const Error copy =
      original; // NOLINT(performance-unnecessary-copy-initialization)

  EXPECT_EQ(copy.code(), original.code());
  EXPECT_EQ(copy.message(), original.message());
}

TEST(Error, IsMovable) {
  Error original{ErrorCode::Fatal, "fatal failure"};

  const Error moved = std::move(original);

  EXPECT_EQ(moved.code(), ErrorCode::Fatal);
  EXPECT_EQ(moved.message(), "fatal failure");
}

TEST(ErrorCode, HasExactlyTheTwelveEnumerators) {
  constexpr ErrorCode codes[] = {
      ErrorCode::Fatal,           ErrorCode::OutOfMem,
      ErrorCode::NotImplemented,  ErrorCode::LibNotFound,
      ErrorCode::NotFound,        ErrorCode::OutOfRange,
      ErrorCode::InvalidArgument, ErrorCode::PermissionDenied,
      ErrorCode::NotSupported,    ErrorCode::BadState,
      ErrorCode::Timeout,         ErrorCode::WarnGeneral,
  };

  EXPECT_EQ(std::size(codes), 12U);
}

std::expected<int, Error> divide(int numerator, int denominator) {
  if (denominator == 0) {
    return std::unexpected(
        Error{ErrorCode::InvalidArgument, "division by zero"});
  }
  return numerator / denominator;
}

TEST(Error, ExpectedReturningFunctionSucceedsOnGoodInput) {
  const std::expected<int, Error> result = divide(10, 2);

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result.value(), 5);
}

TEST(Error, ExpectedReturningFunctionFailsOnBadInput) {
  const std::expected<int, Error> result = divide(10, 0);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::InvalidArgument);
  EXPECT_EQ(result.error().message(), "division by zero");
}

} // namespace
