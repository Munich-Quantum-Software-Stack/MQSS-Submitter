/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// The Child Device rule and the four-step discovery algorithm (see
// src/internal/ChildDiscovery.h), on plain pointers: no Driver, no dlopen.

#include <array>
#include <cstddef>
#include <expected>
#include <gtest/gtest.h>
#include <initializer_list>
#include <internal/ChildDiscovery.h>
#include <internal/DeviceProperties.h>
#include <map>
#include <mqss/submitter/Error.h>
#include <optional>
#include <string>
#include <vector>

namespace {

using mqss::submitter::ErrorCode;
using mqss::submitter::internal::ChildLinks;
using mqss::submitter::internal::discoverChildren;
using mqss::submitter::internal::ListReadError;

using ReadResult = std::expected<std::vector<void *>, ListReadError>;

// Stable fake handles. `outside` is never listed in DEVICES.
std::array<int, 8> storage{};
void *h(std::size_t i) { return &storage.at(i); }
void *outside() { return &storage.at(7); }

// A successful CHILDDEVICES answer listing `handles`.
ReadResult listOf(std::initializer_list<void *> handles) {
  return std::vector<void *>(handles);
}

ReadResult noChildren() {
  return std::unexpected(ListReadError{.malformed = false, .status = -9});
}

// Runs discovery over `devices`; a Device without an entry in `answers`
// answers NOTSUPPORTED.
std::vector<ChildLinks>
discover(const std::vector<void *> &devices,
         const std::map<std::size_t, ReadResult> &answers) {
  return discoverChildren(devices, [&](std::size_t index) -> ReadResult {
    const auto found = answers.find(index);
    return found != answers.end() ? found->second : noChildren();
  });
}

bool mentions(const std::optional<mqss::submitter::Error> &error,
              const std::string &text) {
  return error.has_value() && error->message().find(text) != std::string::npos;
}

void expectTopLevelWithoutChildren(const ChildLinks &links) {
  EXPECT_FALSE(links.parent.has_value());
  EXPECT_TRUE(links.children.empty());
}

TEST(ChildDiscovery, NotSupportedEverywhereMeansNoChildrenAndNoErrors) {
  const auto links = discover({h(0), h(1)}, {});

  ASSERT_EQ(links.size(), 2U);
  for (const auto &entry : links) {
    expectTopLevelWithoutChildren(entry);
    EXPECT_FALSE(entry.childrenError.has_value());
  }
}

TEST(ChildDiscovery, EmptyListMeansNoChildren) {
  const auto links = discover({h(0)}, {{0, ReadResult{}}});

  expectTopLevelWithoutChildren(links[0]);
  EXPECT_FALSE(links[0].childrenError.has_value());
}

TEST(ChildDiscovery, AcceptedListLinksChildrenInListOrder) {
  // DEVICES = [P, c1, c0], P -> [c0, c1]
  const auto links = discover({h(0), h(2), h(1)}, {{0, listOf({h(1), h(2)})}});

  EXPECT_FALSE(links[0].childrenError.has_value());
  EXPECT_EQ(links[0].children, (std::vector<std::size_t>{2, 1}));
  EXPECT_EQ(links[1].parent, 0U);
  EXPECT_EQ(links[2].parent, 0U);
  EXPECT_FALSE(links[0].parent.has_value());
}

TEST(ChildDiscovery, AFailingQueryStoresTheMappedErrorOnThatDeviceOnly) {
  const auto links = discover(
      {h(0), h(1), h(2)},
      {{0, std::unexpected(ListReadError{.malformed = false, .status = -8})},
       {1, listOf({h(2)})}});

  ASSERT_TRUE(links[0].childrenError.has_value());
  EXPECT_EQ(links[0].childrenError->code(), ErrorCode::PermissionDenied);
  EXPECT_EQ(links[1].children, (std::vector<std::size_t>{2}));
}

TEST(ChildDiscovery, MalformedAnswerBreaksRulePart3) {
  const auto links = discover(
      {h(0), h(1)}, {{0, std::unexpected(ListReadError{.malformed = true})}});

  ASSERT_TRUE(links[0].childrenError.has_value());
  EXPECT_EQ(links[0].childrenError->code(), ErrorCode::NotSupported);
  EXPECT_TRUE(mentions(links[0].childrenError, "rule part 3"));
  expectTopLevelWithoutChildren(links[1]);
}

TEST(ChildDiscovery, EachPerListViolationRejectsOnlyThatList) {
  struct Case {
    std::string name;
    std::vector<void *> devices;
    std::vector<void *> list;
    std::string rule;
  };
  const std::vector<Case> cases{
      {"null handle", {h(0), h(1)}, {h(1), nullptr}, "rule part 3"},
      {"the Device itself", {h(0), h(1)}, {h(0)}, "rule part 3"},
      {"repeated handle", {h(0), h(1)}, {h(1), h(1)}, "rule part 3"},
      {"not in DEVICES", {h(0), h(1)}, {h(1), outside()}, "rule parts 1-2"},
      {"listed twice in DEVICES", {h(0), h(1), h(1)}, {h(1)}, "rule part 3"},
  };
  for (const auto &testCase : cases) {
    const auto links =
        discover(testCase.devices, {{0, ReadResult{testCase.list}}});

    ASSERT_TRUE(links[0].childrenError.has_value()) << testCase.name;
    EXPECT_EQ(links[0].childrenError->code(), ErrorCode::NotSupported)
        << testCase.name;
    EXPECT_TRUE(mentions(links[0].childrenError, testCase.rule))
        << testCase.name << ": " << links[0].childrenError->message();
    for (const auto &entry : links) {
      expectTopLevelWithoutChildren(entry);
    }
  }
}

// A cycle: A->[B], B->[A].
TEST(ChildDiscovery, ACycleRejectsBothListsAndKeepsBothTopLevel) {
  const auto links =
      discover({h(0), h(1)}, {{0, listOf({h(1)})}, {1, listOf({h(0)})}});

  for (const auto &entry : links) {
    ASSERT_TRUE(entry.childrenError.has_value());
    EXPECT_TRUE(mentions(entry.childrenError, "rule part 4"));
    expectTopLevelWithoutChildren(entry);
  }
}

// A grandchild: A->[B], B->[C].
TEST(ChildDiscovery, AGrandchildRejectsTheGrandparentListOnly) {
  const auto links =
      discover({h(0), h(1), h(2)}, {{0, listOf({h(1)})}, {1, listOf({h(2)})}});

  EXPECT_TRUE(mentions(links[0].childrenError, "rule part 4"));
  expectTopLevelWithoutChildren(links[0]);
  EXPECT_FALSE(links[1].parent.has_value());
  EXPECT_EQ(links[1].children, (std::vector<std::size_t>{2}));
  EXPECT_EQ(links[2].parent, 1U);
}

// A child claimed twice: A->[x, y], B->[x].
TEST(ChildDiscovery, AChildClaimedTwiceRejectsBothClaimingLists) {
  // DEVICES = [A, B, x, y]
  const auto links = discover({h(0), h(1), h(2), h(3)},
                              {{0, listOf({h(2), h(3)})}, {1, listOf({h(2)})}});

  EXPECT_TRUE(mentions(links[0].childrenError, "rule part 4"));
  EXPECT_TRUE(mentions(links[1].childrenError, "rule part 4"));
  for (const auto &entry : links) {
    expectTopLevelWithoutChildren(entry);
  }
}

// A rejected list takes no part in rule part 4: A->[x, u] with u not in
// DEVICES, B->[x].
TEST(ChildDiscovery, ARejectedListTakesNoPartInRulePart4) {
  // DEVICES = [A, B, x]
  const auto links =
      discover({h(0), h(1), h(2)},
               {{0, listOf({h(2), outside()})}, {1, listOf({h(2)})}});

  EXPECT_TRUE(mentions(links[0].childrenError, "rule parts 1-2"));
  EXPECT_FALSE(links[1].childrenError.has_value());
  EXPECT_EQ(links[1].children, (std::vector<std::size_t>{2}));
  EXPECT_EQ(links[2].parent, 1U);
}

TEST(ChildDiscovery, ValidAndInvalidParentsWithDisjointListsAreIndependent) {
  // DEVICES = [A, a1, B, b1, C, c1]; B's list names a handle outside DEVICES.
  const auto links = discover({h(0), h(1), h(2), h(3), h(4), h(5)},
                              {{0, listOf({h(1)})},
                               {2, listOf({h(3), outside()})},
                               {4, listOf({h(5)})}});

  EXPECT_EQ(links[0].children, (std::vector<std::size_t>{1}));
  EXPECT_EQ(links[1].parent, 0U);
  EXPECT_TRUE(links[2].childrenError.has_value());
  EXPECT_FALSE(links[3].parent.has_value()); // b1 stays top-level
  EXPECT_EQ(links[4].children, (std::vector<std::size_t>{5}));
  EXPECT_EQ(links[5].parent, 4U);
}

} // namespace
