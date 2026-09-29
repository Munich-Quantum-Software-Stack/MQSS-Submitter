/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <expected>
#include <format>
#include <internal/DriverImpl.h>
#include <internal/JobPlacement.h>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <mqss/submitter/Placement.h>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mqss::submitter::internal {

namespace {

// The attempts of one submitJob call, in order, for the Error that reports
// them when none submits.
class ChainLog {
public:
  // A failed attempt: its workflow and Device(s), the failing stage and its
  // error. The first one sets the combined Error's code.
  void add(std::string_view label, std::string_view stage, const Error &error) {
    if (!firstErrorCode) {
      firstErrorCode = error.code();
    }
    entries.push_back(std::format("{}: {}: {}", label, stage, error.message()));
  }

  // A workflow skipped without a Driver call; it sets no code.
  void skip(std::string entry) { entries.push_back(std::move(entry)); }

  [[nodiscard]] ErrorCode firstCode() const {
    return firstErrorCode.value_or(ErrorCode::Fatal);
  }

  [[nodiscard]] Error error(ErrorCode code) const {
    std::string message = "every placement failed: ";
    for (std::size_t i = 0; i < entries.size(); ++i) {
      if (i > 0) {
        message += "; ";
      }
      message += entries[i];
    }
    return Error{code, std::move(message)};
  }

private:
  std::vector<std::string> entries;
  std::optional<ErrorCode> firstErrorCode;
};

// A batch Job's PROGRAM: the one-element list holding the member Job's
// handle.
std::vector<std::byte> batchListOf(const void *rawJob) {
  std::vector<std::byte> list(sizeof(rawJob));
  std::memcpy(list.data(), static_cast<const void *>(&rawJob), sizeof(rawJob));
  return list;
}

} // namespace

bool JobPlacement::supportsBatchJobs(const Device &device) {
  if (device.driver_ == nullptr || !device.driver_->descriptor().hasBatchJobs) {
    return false;
  }
  if (const auto *record = device.driver_->findRecord(device.rawDevice_);
      record != nullptr && record->batchJobs.has_value()) {
    return *record->batchJobs;
  }
  // The check Job is never submitted, and is freed on return.
  auto check = device.createJob();
  if (!check) {
    return false;
  }
  const auto answer =
      check->setRawFormat(device.driver_->descriptor().programFormatBatchJob);
  rememberBatchAnswer(device, answer);
  return answer.has_value();
}

std::expected<Job, Error> JobPlacement::submit(const Device &device,
                                               const JobRequest &request,
                                               const Placement &placement) {
  if (request.format == mqss::protocol::v1::CIRCUIT_FORMAT_BATCHJOB) {
    return std::unexpected(
        Error{ErrorCode::InvalidArgument,
              "payload format BATCHJOB is set by Device::createBatchJob, not "
              "by submitJob"});
  }
  if (placement.kind_ == Placement::Kind::Self) {
    auto attempt = runSingle(device, request, Workflow::Standalone);
    if (!attempt) {
      return std::unexpected(std::move(attempt.error().error));
    }
    return std::move(*attempt);
  }

  // A Device whose child list is unusable counts as having none; the reason
  // is kept for the Error.
  std::optional<Error> childrenError;
  std::vector<std::size_t> childIndices;
  if (device.driver_->descriptor().hasChildDevices) {
    if (const auto *record = device.driver_->findRecord(device.rawDevice_);
        record != nullptr) {
      childrenError = record->childrenError;
      if (!childrenError) {
        childIndices = record->children;
      }
    }
  }

  if (placement.kind_ == Placement::Kind::On) {
    const auto &records = device.driver_->devices();
    const auto found = std::ranges::find_if(
        childIndices, [&records, &placement](std::size_t index) {
          return records[index].rawDevice == placement.rawDevice_;
        });
    if (placement.driver_ != device.driver_ || found == childIndices.end()) {
      return std::unexpected(notAChild(device, placement, childrenError));
    }
    return runChain(device, childAt(device, *found), request,
                    /*withStandalone=*/false);
  }

  if (childIndices.empty()) {
    auto attempt = runSingle(device, request, Workflow::Standalone);
    if (attempt) {
      return std::move(*attempt);
    }
    if (!childrenError) {
      return std::unexpected(std::move(attempt.error().error));
    }
    const AttemptFailure &failure = attempt.error();
    return std::unexpected(
        Error{failure.error.code(),
              std::format("every placement failed: Standalone on {}: {}: {}; "
                          "child workflows skipped: {}",
                          device.name(), failure.stage, failure.error.message(),
                          childrenError->message())});
  }
  return runChain(device, childAt(device, childIndices.front()), request,
                  /*withStandalone=*/true);
}

JobPlacement::AttemptFailure JobPlacement::beforeSubmit(Error error,
                                                        std::string stage) {
  return AttemptFailure{.error = std::move(error), .stage = std::move(stage)};
}

JobPlacement::AttemptFailure JobPlacement::atSubmit(Error error) {
  // QDMI defines these three as "not supported / invalid arguments", which
  // a Driver returns without accepting work. Anything else may have been
  // accepted, so submitting the Payload again could run it twice.
  const ErrorCode code = error.code();
  const bool definitive = code == ErrorCode::NotSupported ||
                          code == ErrorCode::InvalidArgument ||
                          code == ErrorCode::NotImplemented;
  return AttemptFailure{
      .error = std::move(error), .stage = "submit", .uncertain = !definitive};
}

void JobPlacement::rememberBatchAnswer(
    const Device &device, const std::expected<void, Error> &answer) {
  if (answer.has_value()) {
    device.driver_->storeBatchJobs(device.rawDevice_, true);
    return;
  }
  const ErrorCode code = answer.error().code();
  if (code == ErrorCode::NotSupported || code == ErrorCode::InvalidArgument) {
    device.driver_->storeBatchJobs(device.rawDevice_, false);
  }
}

Device JobPlacement::childAt(const Device &parent, std::size_t index) {
  const auto &child = parent.driver_->devices()[index];
  return Device{child.name, child.name,
                static_cast<RawDevice *>(child.rawDevice), parent.driver_};
}

Error JobPlacement::notAChild(const Device &parent, const Placement &placement,
                              const std::optional<Error> &childrenError) {
  std::string given = "the given Device";
  if (placement.driver_ != nullptr) {
    if (const auto *record =
            placement.driver_->findRecord(placement.rawDevice_);
        record != nullptr && !record->name.empty()) {
      given = record->name;
    }
  }
  std::string message;
  if (placement.driver_ != parent.driver_) {
    message = std::format("placement: {} belongs to a different Driver than {}",
                          given, parent.name());
  } else {
    message = std::format("placement: {} is not a Child Device of {}", given,
                          parent.name());
  }
  if (childrenError) {
    message += std::format(": the child list of {} is unusable: {}",
                           parent.name(), childrenError->message());
  }
  return Error{ErrorCode::InvalidArgument, std::move(message)};
}

std::expected<Job, Error> JobPlacement::runChain(const Device &parent,
                                                 const Device &child,
                                                 const JobRequest &request,
                                                 bool withStandalone) {
  ChainLog log;
  // Logs a failed attempt; returns the Error that ends the chain if the
  // Device may have accepted the Job.
  const auto fail =
      [&log](std::string_view label,
             const AttemptFailure &failure) -> std::optional<Error> {
    log.add(label, failure.stage, failure.error);
    if (failure.uncertain) {
      return log.error(failure.error.code());
    }
    return std::nullopt;
  };

  // Child Devices exist only from Spec Version 1.3.1, which has batch Jobs,
  // so only a cached refusal rules ChildBatch out.
  const auto *record = parent.driver_->findRecord(parent.rawDevice_);
  if (record != nullptr && record->batchJobs.has_value() &&
      !*record->batchJobs) {
    log.skip(std::format(
        "ChildBatch on {}: skipped (Parent Device refuses batch Jobs)",
        parent.name()));
  } else {
    auto attempt = runChildBatch(parent, child, request);
    if (attempt) {
      return std::move(*attempt);
    }
    if (auto stop = fail(std::format("ChildBatch on {} (batch) / {} (member)",
                                     parent.name(), child.name()),
                         attempt.error())) {
      return std::unexpected(std::move(*stop));
    }
  }

  auto childStandalone = runSingle(child, request, Workflow::ChildStandalone);
  if (childStandalone) {
    return std::move(*childStandalone);
  }
  if (auto stop = fail(std::format("ChildStandalone on {}", child.name()),
                       childStandalone.error())) {
    return std::unexpected(std::move(*stop));
  }

  if (withStandalone) {
    auto standalone = runSingle(parent, request, Workflow::Standalone);
    if (standalone) {
      return std::move(*standalone);
    }
    if (auto stop = fail(std::format("Standalone on {}", parent.name()),
                         standalone.error())) {
      return std::unexpected(std::move(*stop));
    }
  }
  return std::unexpected(log.error(log.firstCode()));
}

JobPlacement::Attempt JobPlacement::runSingle(const Device &target,
                                              const JobRequest &request,
                                              Workflow workflow) {
  auto job = target.createJob();
  if (!job) {
    return std::unexpected(beforeSubmit(job.error(), "create job"));
  }
  if (auto set = job->setPayload(request.format, request.payload); !set) {
    return std::unexpected(beforeSubmit(set.error(), "set payload"));
  }
  if (auto set = job->setNumShots(request.numShots); !set) {
    return std::unexpected(beforeSubmit(set.error(), "set shot count"));
  }
  // Set before the submit: after it, only non-throwing moves remain.
  job->workflow_ = workflow;
  if (auto submitted = job->submit(); !submitted) {
    return std::unexpected(atSubmit(submitted.error()));
  }
  return std::move(*job);
}

JobPlacement::Attempt JobPlacement::runChildBatch(const Device &parent,
                                                  const Device &child,
                                                  const JobRequest &request) {
  // Declared before `batch`, so every early return destroys the batch Job
  // first: a Driver never sees a batch outlive its member.
  std::optional<Job> member;
  auto batch = parent.createJob();
  if (!batch) {
    return std::unexpected(beforeSubmit(batch.error(), "create batch job"));
  }
  // Only the format, before anything else touches the batch Job, so a
  // refusal is the Device's answer to the batch format itself.
  const auto formatSet =
      batch->setRawFormat(parent.driver_->descriptor().programFormatBatchJob);
  rememberBatchAnswer(parent, formatSet);
  if (!formatSet) {
    return std::unexpected(beforeSubmit(formatSet.error(), "set batch format"));
  }
  auto created = child.createJob();
  if (!created) {
    return std::unexpected(beforeSubmit(created.error(), "create member job"));
  }
  member.emplace(std::move(*created));
  if (auto set = member->setPayload(request.format, request.payload); !set) {
    return std::unexpected(beforeSubmit(set.error(), "set payload"));
  }
  // SHOTSNUM goes on the member Job only, never on the batch Job.
  if (auto set = member->setNumShots(request.numShots); !set) {
    return std::unexpected(beforeSubmit(set.error(), "set shot count"));
  }
  if (auto set = batch->setRawProgram(batchListOf(member->rawJob_)); !set) {
    return std::unexpected(beforeSubmit(set.error(), "set batch list"));
  }
  // One owner from here on, built before the submit: after it, only
  // non-throwing moves remain.
  Job pair = Job::childBatch(*member, *batch);
  if (auto submitted = pair.submitControlJob(); !submitted) {
    return std::unexpected(atSubmit(submitted.error()));
  }
  return pair;
}

} // namespace mqss::submitter::internal
