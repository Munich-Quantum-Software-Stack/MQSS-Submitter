/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "probe/Probe.h"

#include "probe/Payloads.h"
#include "probe/Verdicts.h"

#include <algorithm>
#include <chrono>
#include <complex>
#include <cstddef>
#include <mqss/protocol/v1/messages.pb.h>
#include <mqss/submitter/Capability.h>
#include <mqss/submitter/Client.h>
#include <mqss/submitter/Device.h>
#include <mqss/submitter/Driver.h>
#include <mqss/submitter/Error.h>
#include <mqss/submitter/Job.h>
#include <mqss/submitter/Operation.h>
#include <mqss/submitter/Site.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mqss::submitter::probe {
namespace {

std::string identity(const std::string &value) { return value; }

std::string fromUInt(const std::uint64_t value) {
  return std::to_string(value);
}

std::string fromDouble(const double value) { return std::to_string(value); }

std::string fromBool(const bool value) { return value ? "true" : "false"; }

std::string fromPulseSupportLevel(const PulseSupportLevel level) {
  switch (level) {
  case PulseSupportLevel::None:
    return "None";
  case PulseSupportLevel::Site:
    return "Site";
  case PulseSupportLevel::Channel:
    return "Channel";
  case PulseSupportLevel::SiteAndChannel:
    return "SiteAndChannel";
  }
  return "Unknown";
}

std::string capabilityName(const Capability capability) {
  switch (capability) {
  case Capability::Reattachment:
    return "Reattachment";
  case Capability::BatchJobs:
    return "BatchJobs";
  case Capability::QueuePosition:
    return "QueuePosition";
  case Capability::QueueLength:
    return "QueueLength";
  }
  return "Unknown";
}

std::string capabilityDetail(const Capability capability, bool supported) {
  if (capability == Capability::BatchJobs) {
    return supported ? "Device accepts the batch format"
                     : "Device refuses the batch format, or Spec Version "
                       "lacks it";
  }
  return supported ? "available on this Spec Version"
                   : "absent on this Spec Version";
}

std::string workflowName(std::optional<Workflow> workflow) {
  if (!workflow.has_value()) {
    return "no workflow";
  }
  switch (*workflow) {
  case Workflow::Standalone:
    return "Standalone";
  case Workflow::ChildStandalone:
    return "ChildStandalone";
  case Workflow::ChildBatch:
    return "ChildBatch";
  }
  return "Unknown";
}

std::string fromJobStatus(const JobStatus status) {
  switch (status) {
  case JobStatus::Created:
    return "Created";
  case JobStatus::Submitted:
    return "Submitted";
  case JobStatus::Queued:
    return "Queued";
  case JobStatus::Running:
    return "Running";
  case JobStatus::Done:
    return "Done";
  case JobStatus::Canceled:
    return "Canceled";
  case JobStatus::Failed:
    return "Failed";
  }
  return "Unknown";
}

// A row whose prerequisite failed says so, instead of repeating the same
// downstream BadState a dozen times and burying the one real finding.
Row blockedRow(std::string call, std::string_view prerequisite) {
  return skippedRow(std::move(call), "blocked: " + std::string(prerequisite) +
                                         " did not succeed");
}

void appendResultRows(const Job &job, Section &section) {
  section.rows.push_back(
      rowFrom("Job::counts()", job.counts(), [](const Counts &counts) {
        return std::to_string(counts.size()) + " distinct outcomes";
      }));
  section.rows.push_back(rowFrom(
      "Job::shots()", job.shots(), [](const std::vector<std::string> &shots) {
        return std::to_string(shots.size()) + " shots";
      }));
  section.rows.push_back(
      rowFrom("Job::denseStatevector()", job.denseStatevector(),
              [](const std::vector<std::complex<double>> &amplitudes) {
                return std::to_string(amplitudes.size()) + " amplitudes";
              }));
  section.rows.push_back(
      rowFrom("Job::denseProbabilities()", job.denseProbabilities(),
              [](const std::vector<double> &probabilities) {
                return std::to_string(probabilities.size()) + " probabilities";
              }));
  section.rows.push_back(
      rowFrom("Job::sparseStatevector()", job.sparseStatevector(),
              [](const auto &amplitudes) {
                return std::to_string(amplitudes.size()) + " amplitudes";
              }));
  section.rows.push_back(
      rowFrom("Job::sparseProbabilities()", job.sparseProbabilities(),
              [](const auto &probabilities) {
                return std::to_string(probabilities.size()) + " probabilities";
              }));
}

void appendSkippedResultRows(Section &section, std::string_view prerequisite) {
  for (const std::string_view call :
       {"Job::counts()", "Job::shots()", "Job::denseStatevector()",
        "Job::denseProbabilities()", "Job::sparseStatevector()",
        "Job::sparseProbabilities()"}) {
    section.rows.push_back(blockedRow(std::string(call), prerequisite));
  }
}

// Tries each setup step and submission, recording every result even if a
// setter fails. Returns the Job only when creation and submission succeed.
std::optional<Job> buildJob(Device &device, const ProbeOptions &options,
                            const SelectedPayload &payload,
                            const std::string &callPrefix, Section &section) {
  auto job = device.createJob();
  section.rows.push_back(rowFrom(callPrefix + "Device::createJob()", job,
                                 [](const Job &) { return "created"; }));
  if (!job.has_value()) {
    for (const char *call :
         {"Job::setPayload()", "Job::setNumShots()", "Job::submit()"}) {
      section.rows.push_back(
          blockedRow(callPrefix + call, "Device::createJob()"));
    }
    return std::nullopt;
  }

  const auto payloadSet = job->setPayload(payload.format, payload.bytes);
  section.rows.push_back(
      rowFromVoid(callPrefix + "Job::setPayload()", payloadSet,
                  payload.formatName + ", " +
                      std::to_string(payload.bytes.size()) + " bytes"));
  const auto numShotsSet = job->setNumShots(options.shotCount);
  section.rows.push_back(
      rowFromVoid(callPrefix + "Job::setNumShots()", numShotsSet,
                  std::to_string(options.shotCount) + " shots"));

  const auto submitted = job->submit();
  if (!payloadSet.has_value() && !submitted.has_value() &&
      submitted.error().code() == ErrorCode::BadState) {
    section.rows.push_back(skippedRow(callPrefix + "Job::submit()",
                                      "blocked by the library: Payload not "
                                      "set"));
  } else {
    section.rows.push_back(
        rowFromVoid(callPrefix + "Job::submit()", submitted, "accepted"));
  }
  if (!submitted.has_value()) {
    return std::nullopt;
  }
  return std::move(*job);
}

void appendCustomPropertyRows(Device &device, const ProbeOptions &options,
                              Section &section) {
  if (options.customProperties.empty()) {
    section.rows.push_back(skippedRow(
        "Device::customProperty()",
        "pass --custom-property N:type; the probe cannot guess an index"));
    return;
  }
  for (const CustomPropertyRequest &request : options.customProperties) {
    const std::string index = std::to_string(request.index);
    switch (request.type) {
    case CustomPropertyType::String:
      section.rows.push_back(
          rowFrom("Device::customProperty<std::string>(" + index + ")",
                  device.customProperty<std::string>(request.index), identity));
      break;
    case CustomPropertyType::UInt64:
      section.rows.push_back(rowFrom(
          "Device::customProperty<std::uint64_t>(" + index + ")",
          device.customProperty<std::uint64_t>(request.index), fromUInt));
      break;
    case CustomPropertyType::Double:
      section.rows.push_back(
          rowFrom("Device::customProperty<double>(" + index + ")",
                  device.customProperty<double>(request.index), fromDouble));
      break;
    }
  }
}

} // namespace

void appendDeviceProperties(Device &device, const ProbeOptions &options,
                            Section &section) {
  section.rows.push_back(Row{.call = "Device::name()",
                             .verdict = Verdict::Supported,
                             .detail = std::string(device.name())});
  section.rows.push_back(Row{.call = "Device::deviceId()",
                             .verdict = Verdict::Supported,
                             .detail = std::string(device.deviceId())});

  section.rows.push_back(
      rowFrom("Device::deviceVersion()", device.deviceVersion(), identity));
  section.rows.push_back(
      rowFrom("Device::libraryVersion()", device.libraryVersion(), identity));
  section.rows.push_back(
      rowFrom("Device::status()", device.status(),
              [](const mqss::protocol::v1::BackendStatus status) {
                return mqss::protocol::v1::BackendStatus_Name(status);
              }));
  section.rows.push_back(
      rowFrom("Device::qubitsNum()", device.qubitsNum(), fromUInt));
  section.rows.push_back(
      rowFrom("Device::siteCount()", device.siteCount(), fromUInt));
  section.rows.push_back(rowFrom(
      "Device::sites()", device.sites(), [](const std::vector<Site> &sites) {
        return std::to_string(sites.size()) + " Sites";
      }));
  section.rows.push_back(rowFrom("Device::operations()", device.operations(),
                                 [](const std::vector<Operation> &operations) {
                                   return std::to_string(operations.size()) +
                                          " Operations";
                                 }));
  section.rows.push_back(rowFrom("Device::operationNames()",
                                 device.operationNames(),
                                 [](const std::vector<std::string> &names) {
                                   std::string joined;
                                   for (const std::string &name : names) {
                                     joined += joined.empty() ? "" : ", ";
                                     joined += name;
                                   }
                                   return joined.empty() ? "(none)" : joined;
                                 }));
  section.rows.push_back(rowFrom(
      "Device::couplingMap()", device.couplingMap(), [](const auto &pairs) {
        return std::to_string(pairs.size()) + " Site pairs";
      }));
  section.rows.push_back(rowFrom("Device::needsCalibration()",
                                 device.needsCalibration(), fromBool));
  section.rows.push_back(rowFrom("Device::pulseSupportLevel()",
                                 device.pulseSupportLevel(),
                                 fromPulseSupportLevel));
  section.rows.push_back(
      rowFrom("Device::lengthUnit()", device.lengthUnit(), identity));
  section.rows.push_back(rowFrom("Device::lengthScaleFactor()",
                                 device.lengthScaleFactor(), fromDouble));
  section.rows.push_back(
      rowFrom("Device::durationUnit()", device.durationUnit(), identity));
  section.rows.push_back(rowFrom("Device::durationScaleFactor()",
                                 device.durationScaleFactor(), fromDouble));
  section.rows.push_back(rowFrom("Device::minAtomDistance()",
                                 device.minAtomDistance(),
                                 formatScaled<Dimension::Length>));
  section.rows.push_back(rowFrom(
      "Device::supportedPayloadFormats()", device.supportedPayloadFormats(),
      [](const std::vector<mqss::protocol::v1::CircuitFormat> &formats) {
        std::string joined;
        for (const auto format : formats) {
          joined += joined.empty() ? "" : ", ";
          joined += std::string(formatName(format));
        }
        return joined.empty() ? "(none)" : joined;
      }));
  section.rows.push_back(
      rowFrom("Device::queueLength()", device.queueLength(), fromUInt));

  // `supports()` is itself the non-destructive probe, so its own Row is
  // never an error: the Capability is either present or it is not.
  for (const Capability capability :
       {Capability::Reattachment, Capability::BatchJobs,
        Capability::QueuePosition, Capability::QueueLength}) {
    const bool supported = device.supports(capability);
    section.rows.push_back(Row{
        .call =
            "Device::supports(Capability::" + capabilityName(capability) + ")",
        .verdict = supported ? Verdict::Supported : Verdict::Unsupported,
        .detail = capabilityDetail(capability, supported)});
  }

  appendCustomPropertyRows(device, options, section);
}

void appendSiteAndOperationRows(Device &device, Section &section) {
  const auto sites = device.sites();
  if (!sites.has_value()) {
    section.rows.push_back(rowFromError("Site[0]::*", sites.error()));
  } else if (sites->empty()) {
    section.rows.push_back(
        skippedRow("Site[0]::*", "the Device reports no Sites"));
  } else {
    const Site &site = sites->front();
    section.rows.push_back(
        rowFromOptional("Site[0]::index()", site.index(), fromUInt));
    section.rows.push_back(
        rowFromOptional("Site[0]::name()", site.name(), identity));
    section.rows.push_back(rowFromOptional("Site[0]::t1()", site.t1(),
                                           formatScaled<Dimension::Duration>));
    section.rows.push_back(rowFromOptional("Site[0]::t2()", site.t2(),
                                           formatScaled<Dimension::Duration>));
    section.rows.push_back(rowFromOptional("Site[0]::xCoordinate()",
                                           site.xCoordinate(),
                                           formatScaled<Dimension::Length>));
    section.rows.push_back(rowFromOptional("Site[0]::yCoordinate()",
                                           site.yCoordinate(),
                                           formatScaled<Dimension::Length>));
    section.rows.push_back(rowFromOptional("Site[0]::zCoordinate()",
                                           site.zCoordinate(),
                                           formatScaled<Dimension::Length>));
    section.rows.push_back(
        rowFromOptional("Site[0]::isZone()", site.isZone(), fromBool));
    section.rows.push_back(rowFromOptional("Site[0]::xExtent()", site.xExtent(),
                                           formatScaled<Dimension::Length>));
    section.rows.push_back(rowFromOptional("Site[0]::yExtent()", site.yExtent(),
                                           formatScaled<Dimension::Length>));
    section.rows.push_back(rowFromOptional("Site[0]::zExtent()", site.zExtent(),
                                           formatScaled<Dimension::Length>));
    section.rows.push_back(rowFromOptional("Site[0]::moduleIndex()",
                                           site.moduleIndex(), fromUInt));
    section.rows.push_back(rowFromOptional("Site[0]::submoduleIndex()",
                                           site.submoduleIndex(), fromUInt));
  }

  const auto operations = device.operations();
  if (!operations.has_value()) {
    section.rows.push_back(rowFromError("Operation[0]::*", operations.error()));
    return;
  }
  if (operations->empty()) {
    section.rows.push_back(
        skippedRow("Operation[0]::*", "the Device reports no Operations"));
    return;
  }
  const Operation &operation = operations->front();
  section.rows.push_back(
      rowFrom("Operation[0]::name()", operation.name(), identity));
  section.rows.push_back(rowFrom("Operation[0]::operandSiteCount()",
                                 operation.operandSiteCount(), fromUInt));
  section.rows.push_back(rowFrom("Operation[0]::parametersNum()",
                                 operation.parametersNum(), fromUInt));
  section.rows.push_back(rowFrom("Operation[0]::duration()",
                                 operation.duration(),
                                 formatScaled<Dimension::Duration>));
  section.rows.push_back(
      rowFrom("Operation[0]::fidelity()", operation.fidelity(), fromDouble));
  section.rows.push_back(rowFrom("Operation[0]::interactionRadius()",
                                 operation.interactionRadius(),
                                 formatScaled<Dimension::Length>));
  section.rows.push_back(rowFrom("Operation[0]::blockingRadius()",
                                 operation.blockingRadius(),
                                 formatScaled<Dimension::Length>));
  section.rows.push_back(rowFrom("Operation[0]::idlingFidelity()",
                                 operation.idlingFidelity(), fromDouble));
  section.rows.push_back(
      rowFrom("Operation[0]::isZoned()", operation.isZoned(), fromBool));
  section.rows.push_back(rowFrom("Operation[0]::sites()", operation.sites(),
                                 [](const std::vector<Site> &sites) {
                                   return std::to_string(sites.size()) +
                                          " Sites";
                                 }));
  section.rows.push_back(rowFrom("Operation[0]::meanShuttlingSpeed()",
                                 operation.meanShuttlingSpeed(),
                                 formatScaled<Dimension::Speed>));
}

void appendAutoRows(const Device &device, const ProbeOptions &options,
                    const SelectedPayload &payload, Section &section) {
  auto job = device.submitJob(JobRequest{.format = payload.format,
                                         .payload = payload.bytes,
                                         .numShots = options.shotCount});
  section.rows.push_back(
      rowFrom("Device::submitJob(Auto)", job, [](const Job &submitted) {
        return "ran as " + workflowName(submitted.workflow());
      }));
  if (!job.has_value()) {
    section.rows.push_back(
        blockedRow("[auto] Job::wait()", "Device::submitJob(Auto)"));
    return;
  }
  const auto waited = job->wait(options.timeout);
  section.rows.push_back(rowFrom("[auto] Job::wait()", waited, fromJobStatus));
  const bool finished = waited.has_value() && (*waited == JobStatus::Done ||
                                               *waited == JobStatus::Canceled ||
                                               *waited == JobStatus::Failed);
  if (!finished) {
    section.rows.push_back(
        rowFromVoid("[auto] Job::cancel()", job->cancel(), "cancelled"));
  }
}

void appendJobRows(Device &device, const ProbeOptions &options,
                   Section &section) {
  const auto formats = device.supportedPayloadFormats();
  const auto payload =
      formats.has_value() ? selectPayload(*formats) : std::nullopt;
  if (!payload.has_value()) {
    const std::string reason =
        formats.has_value()
            ? "the Device supports no payload format the probe ships a "
              "Payload for"
            : "Device::supportedPayloadFormats() did not succeed";
    for (const std::string_view call :
         {"Device::createJob()", "Job::setPayload()", "Job::setNumShots()",
          "Job::submit()", "Job::id()", "Job::status()", "Job::wait()",
          "Job::queuePosition()", "Job::payloadFormat()", "Job::payload()",
          "Job::numShots()", "Device::retrieveJob()", "Device::submitJob(Auto)",
          "[auto] Job::wait()", "Device::createBatchJob()", "Job::cancel()"}) {
      section.rows.push_back(skippedRow(std::string(call), reason));
    }
    appendSkippedResultRows(section, "a Payload could not be selected");
    return;
  }

  auto job = buildJob(device, options, *payload, "", section);
  if (!job.has_value()) {
    for (const std::string_view call :
         {"Job::id()", "Job::status()", "Job::wait()", "Job::queuePosition()",
          "Job::payloadFormat()", "Job::payload()", "Job::numShots()",
          "Device::retrieveJob()"}) {
      section.rows.push_back(blockedRow(std::string(call), "Job::submit()"));
    }
    appendSkippedResultRows(section, "Job::submit()");
  } else {
    const auto jobId = job->id();
    section.rows.push_back(rowFrom("Job::id()", jobId, identity));
    section.rows.push_back(
        rowFrom("Job::status()", job->status(), fromJobStatus));
    section.rows.push_back(
        rowFrom("Job::queuePosition()", job->queuePosition(), fromUInt));

    const auto waited = job->wait(options.timeout);
    section.rows.push_back(rowFrom("Job::wait()", waited, fromJobStatus));

    section.rows.push_back(
        rowFrom("Job::payloadFormat()", job->payloadFormat(),
                [](const mqss::protocol::v1::CircuitFormat format) {
                  return std::string(formatName(format));
                }));
    section.rows.push_back(rowFrom("Job::payload()", job->payload(),
                                   [](const std::vector<std::byte> &bytes) {
                                     return std::to_string(bytes.size()) +
                                            " bytes echoed back";
                                   }));
    section.rows.push_back(
        rowFrom("Job::numShots()", job->numShots(), fromUInt));

    if (waited.has_value() && *waited == JobStatus::Done) {
      appendResultRows(*job, section);
    } else {
      appendSkippedResultRows(section, "Job::wait() reaching Done");
    }

    if (!device.supports(Capability::Reattachment)) {
      section.rows.push_back(
          skippedRow("Device::retrieveJob()",
                     "Capability::Reattachment is absent on this Spec "
                     "Version"));
    } else if (!jobId.has_value()) {
      section.rows.push_back(blockedRow("Device::retrieveJob()", "Job::id()"));
    } else {
      section.rows.push_back(
          rowFrom("Device::retrieveJob()", device.retrieveJob(*jobId),
                  [](const Job &) { return "re-attached"; }));
    }
  }

  appendAutoRows(device, options, *payload, section);

  if (!device.supports(Capability::BatchJobs)) {
    section.rows.push_back(
        skippedRow("Device::createBatchJob()",
                   "Device refuses the batch format, or Spec Version lacks "
                   "it"));
  } else {
    section.rows.push_back(rowFrom("Device::createBatchJob()",
                                   device.createBatchJob({}),
                                   [](const Job &) { return "created"; }));
  }

  // A second, throwaway Job exists purely so cancel() can be probed without
  // destroying the Job whose Results were just read.
  auto throwaway = buildJob(device, options, *payload, "[cancel] ", section);
  if (!throwaway.has_value()) {
    section.rows.push_back(
        blockedRow("Job::cancel()", "[cancel] Job::submit()"));
    return;
  }
  section.rows.push_back(
      rowFromVoid("Job::cancel()", throwaway->cancel(), "cancelled"));
}

Report probeDriver(const ProbeOptions &options) {
  Report report{.driverPath = options.driverPath.string()};
  Client client;
  const SessionConfig driverOptions{.token = options.token};

  // Loaded once and kept alive for the whole probe run: dropping this
  // handle unloads the Driver (and every Device library it loaded), so a
  // second `Client::loadDriver`/`openDevice` call here would force a
  // needless unload/reload cycle that some Drivers cannot survive.
  auto driver = client.loadDriver(options.driverPath, driverOptions);
  if (!driver.has_value()) {
    report.sections.push_back(Section{
        .title = "Driver",
        .rows = {rowFromError("Client::loadDriver()", driver.error())}});
    return report;
  }

  std::vector<Device> devices = driver->devices();
  if (options.deviceName.has_value()) {
    auto found = std::ranges::find(devices, *options.deviceName, &Device::name);
    if (found == devices.end()) {
      report.sections.push_back(Section{
          .title = "Driver",
          .rows = {Row{.call = "Driver::devices()",
                       .verdict = Verdict::Error,
                       .detail = "no Device named \"" + *options.deviceName +
                                 "\" on this Driver"}}});
      return report;
    }
    std::vector<Device> selected;
    selected.push_back(std::move(*found));
    devices = std::move(selected);
  }

  if (devices.empty()) {
    report.sections.push_back(
        Section{.title = "Driver",
                .rows = {Row{.call = "Driver::devices()",
                             .verdict = Verdict::Supported,
                             .detail = "the Driver reports no Devices"}}});
    return report;
  }

  for (Device &device : devices) {
    Section section{.title = "Device: `" + std::string(device.name()) + "`"};
    appendDeviceProperties(device, options, section);
    appendSiteAndOperationRows(device, section);
    appendJobRows(device, options, section);
    report.sections.push_back(std::move(section));
  }
  return report;
}

} // namespace mqss::submitter::probe
