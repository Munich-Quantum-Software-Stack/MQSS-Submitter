/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Checked two-call list reads: a malformed answer is reported apart from a
// negative status, and nothing is allocated for a size that is not a multiple
// of the element size or exceeds the vector's max_size().

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <gtest/gtest.h>
#include <internal/DeviceProperties.h>
#include <limits>
#include <mqss/submitter/Error.h>
#include <optional>
#include <vector>

namespace {

using mqss::submitter::ErrorCode;
using mqss::submitter::internal::PropertyInvoke;
using mqss::submitter::internal::queryListProperty;
using mqss::submitter::internal::readCheckedList;

// Answers the size call and the value call from fixed values and records
// what the reader passed.
struct ScriptedList {
  int firstStatus = 0;
  std::size_t firstSize = 0;
  int secondStatus = 0;
  std::optional<std::size_t> secondSize; // defaults to firstSize
  bool secondReportsSize = true;         // false: size_ret left untouched
  std::vector<std::byte> content;
  int calls = 0;
  std::size_t sizePassedOnSecondCall = 0;

  PropertyInvoke invoke() {
    return [this](std::size_t size, void *value, std::size_t *sizeRet) {
      ++calls;
      if (value == nullptr) {
        if (sizeRet != nullptr) {
          *sizeRet = firstSize;
        }
        return firstStatus;
      }
      sizePassedOnSecondCall = size;
      std::memcpy(value, content.data(), std::min(size, content.size()));
      if (sizeRet != nullptr && secondReportsSize) {
        *sizeRet = secondSize.value_or(firstSize);
      }
      return secondStatus;
    };
  }
};

std::vector<std::byte> bytesOf(const std::vector<int> &values) {
  std::vector<std::byte> bytes(values.size() * sizeof(int));
  std::memcpy(bytes.data(), values.data(), bytes.size());
  return bytes;
}

TEST(CheckedListRead, ReadsAWellFormedListPassingTheAllocatedByteCount) {
  ScriptedList script{.firstSize = 2 * sizeof(int), .content = bytesOf({7, 9})};

  const auto result = readCheckedList<int>(script.invoke());

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(*result, (std::vector<int>{7, 9}));
  EXPECT_EQ(script.sizePassedOnSecondCall, 2 * sizeof(int));
}

TEST(CheckedListRead, ZeroSizeIsAnEmptyListWithoutASecondCall) {
  ScriptedList script{.firstSize = 0};

  const auto result = readCheckedList<int>(script.invoke());

  ASSERT_TRUE(result.has_value());
  EXPECT_TRUE(result->empty());
  EXPECT_EQ(script.calls, 1);
}

TEST(CheckedListRead, WarningStatusesCountAsSuccess) {
  ScriptedList script{.firstStatus = 1,
                      .firstSize = sizeof(int),
                      .secondStatus = 1,
                      .content = bytesOf({4})};

  const auto result = readCheckedList<int>(script.invoke());

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(*result, (std::vector<int>{4}));
}

TEST(CheckedListRead, FirstCallFailureIsAStatusNotMalformed) {
  ScriptedList script{.firstStatus = -9};

  const auto result = readCheckedList<int>(script.invoke());

  ASSERT_FALSE(result.has_value());
  EXPECT_FALSE(result.error().malformed);
  EXPECT_EQ(result.error().status, -9);
}

TEST(CheckedListRead, SecondCallFailureIsAStatusNotMalformed) {
  ScriptedList script{
      .firstSize = sizeof(int), .secondStatus = -1, .content = bytesOf({4})};

  const auto result = readCheckedList<int>(script.invoke());

  ASSERT_FALSE(result.has_value());
  EXPECT_FALSE(result.error().malformed);
  EXPECT_EQ(result.error().status, -1);
}

TEST(CheckedListRead, SizeNotAMultipleIsMalformedWithoutASecondCall) {
  ScriptedList script{.firstSize = sizeof(int) + 1};

  const auto result = readCheckedList<int>(script.invoke());

  ASSERT_FALSE(result.has_value());
  EXPECT_TRUE(result.error().malformed);
  EXPECT_EQ(script.calls, 1);
}

TEST(CheckedListRead, SizeAboveMaxSizeIsMalformedWithoutASecondCall) {
  constexpr std::size_t kOversized =
      std::numeric_limits<std::size_t>::max() / sizeof(void *) * sizeof(void *);
  ScriptedList script{.firstSize = kOversized};

  const auto result = readCheckedList<void *>(script.invoke());

  ASSERT_FALSE(result.has_value());
  EXPECT_TRUE(result.error().malformed);
  EXPECT_EQ(script.calls, 1);
}

TEST(CheckedListRead, SizeChangedBetweenCallsIsMalformed) {
  ScriptedList script{.firstSize = 2 * sizeof(int),
                      .secondSize = sizeof(int),
                      .content = bytesOf({7, 9})};

  const auto result = readCheckedList<int>(script.invoke());

  ASSERT_FALSE(result.has_value());
  EXPECT_TRUE(result.error().malformed);
}

// The value call must report the same size as the size call; one that
// reports no size at all fails that check.
TEST(CheckedListRead, SecondCallThatReportsNoSizeIsMalformed) {
  ScriptedList script{.firstSize = 2 * sizeof(int),
                      .secondReportsSize = false,
                      .content = bytesOf({7, 9})};

  const auto result = readCheckedList<int>(script.invoke());

  ASSERT_FALSE(result.has_value());
  EXPECT_TRUE(result.error().malformed);
  EXPECT_EQ(queryListProperty<int>(script.invoke(), "sites").error().code(),
            ErrorCode::Fatal);
}

TEST(CheckedListRead, QueryListPropertyMapsMalformedToFatal) {
  ScriptedList script{.firstSize = sizeof(int) + 1};

  const auto result = queryListProperty<int>(script.invoke(), "sites");

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::Fatal);
}

TEST(CheckedListRead, QueryListPropertyMapsAStatusThroughItsErrorCode) {
  ScriptedList script{.firstStatus = -9};

  const auto result = queryListProperty<int>(script.invoke(), "sites");

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error().code(), ErrorCode::NotSupported);
}

} // namespace
