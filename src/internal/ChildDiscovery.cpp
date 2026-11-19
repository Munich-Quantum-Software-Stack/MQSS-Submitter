/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <algorithm>
#include <cstddef>
#include <expected>
#include <format>
#include <internal/ChildDiscovery.h>
#include <internal/DeviceProperties.h>
#include <iterator>
#include <mqss/submitter/Error.h>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace mqss::submitter::internal {

namespace {

// QDMI_ERROR_NOTSUPPORTED, stable across every supported Spec Version --
// mirrored here, not included from any vendored QDMI header. Verified
// against every vendored header in
// tests/qdmi/MirroredConstantsSignatureCheck.cpp.
constexpr int QdmiErrorNotSupported = -9;

// Rule parts 1-3 for one list: returns the listed children's indices into
// `devices`, or the part of the rule the list breaks.
std::expected<std::vector<std::size_t>, std::string>
checkListOnItsOwn(std::span<void *const> devices, std::size_t listing,
                  const std::vector<void *> &list) {
  std::vector<std::size_t> children;
  children.reserve(list.size());
  for (auto it = list.begin(); it != list.end(); ++it) {
    const void *const handle = *it;
    if (handle == nullptr) {
      return std::unexpected("rule part 3: the list holds a null handle");
    }
    if (handle == devices[listing]) {
      return std::unexpected("rule part 3: the list holds the Device itself");
    }
    if (std::find(list.begin(), it, handle) != it) {
      return std::unexpected("rule part 3: the list repeats a handle");
    }
    const auto occurrences = std::ranges::count(devices, handle);
    if (occurrences == 0) {
      return std::unexpected(
          "rule parts 1-2: a listed handle is not one of the Driver's Devices");
    }
    if (occurrences > 1) {
      return std::unexpected("rule part 3: a listed handle appears more than "
                             "once among the Driver's Devices");
    }
    const auto position = std::ranges::find(devices, handle);
    children.push_back(
        static_cast<std::size_t>(std::distance(devices.begin(), position)));
  }
  return children;
}

} // namespace

std::vector<ChildLinks> discoverChildren(std::span<void *const> devices,
                                         const ReadChildrenFn &readChildren) {
  const std::size_t count = devices.size();
  std::vector<ChildLinks> links(count);
  // Lists that passed rule parts 1-3 and are non-empty.
  std::vector<std::optional<std::vector<std::size_t>>> candidates(count);
  // The broken rule part, for each list that is rejected.
  std::vector<std::optional<std::string>> rejected(count);

  // Steps 1 and 2: collect, then check each list on its own.
  for (std::size_t index = 0; index < count; ++index) {
    auto list = readChildren(index);
    if (!list) {
      if (list.error().malformed) {
        rejected[index] = "rule part 3: the CHILDDEVICES answer is malformed";
      } else if (list.error().status != QdmiErrorNotSupported) {
        links[index].childrenError =
            errorForListRead(list.error(), "child Devices");
      }
      continue;
    }
    if (list->empty()) {
      continue;
    }
    auto checked = checkListOnItsOwn(devices, index, *list);
    if (checked) {
      candidates[index] = std::move(*checked);
    } else {
      rejected[index] = std::move(checked.error());
    }
  }

  // Step 3: rule part 4, from step 2's results only, so order never matters.
  std::vector<std::size_t> claims(count, 0);
  for (const auto &candidate : candidates) {
    if (candidate) {
      for (const std::size_t child : *candidate) {
        ++claims[child];
      }
    }
  }
  for (std::size_t index = 0; index < count; ++index) {
    const auto &candidate = candidates[index];
    if (!candidate) {
      continue;
    }
    for (const std::size_t child : *candidate) {
      if (claims[child] > 1) {
        rejected[index] = "rule part 4: a listed Device is also claimed by "
                          "another Device's list";
        break;
      }
      if (candidates[child]) {
        rejected[index] = "rule part 4: a listed Device has child Devices of "
                          "its own";
        break;
      }
    }
  }

  // Step 4: commit.
  for (std::size_t index = 0; index < count; ++index) {
    if (const auto &reason = rejected[index]) {
      links[index].childrenError =
          Error{ErrorCode::NotSupported,
                std::format("the Driver's child Devices break the Child Device "
                            "rule, {}",
                            *reason)};
      continue;
    }
    auto &candidate = candidates[index];
    if (!candidate) {
      continue;
    }
    for (const std::size_t child : *candidate) {
      links[child].parent = index;
    }
    links[index].children = std::move(*candidate);
  }
  return links;
}

} // namespace mqss::submitter::internal
