/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "qdmi.hpp"

#include <cstddef>
#include <expected>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <utility>
#include <vector>

MQSS_SHIM_NS_BEGIN

qdmi::Job::Job(qdmi::Job &&other) noexcept
    : job(other.job), dispatch(other.dispatch) {
  other.job = nullptr;
}

qdmi::Job::~Job() {
  // Destructors ignore failures: there is nobody left to report to.
  if (job != nullptr && dispatch != nullptr) {
    dispatch->jobFree(job);
    job = nullptr;
  }
}

std::expected<void, qdmi::Error> qdmi::Job::submit() {
  return callFunc(dispatch->jobSubmit, "Failed to submit the job.", job);
}

std::expected<void, qdmi::Error> qdmi::Job::cancel() {
  return callFunc(dispatch->jobCancel, "Failed to cancel the job.", job);
}

std::expected<QDMI_Job_Status, qdmi::Error> qdmi::Job::status() {
  QDMI_Job_Status status{};
  return callFunc(dispatch->jobCheck, "Failed to check the job status.", job,
                  &status)
      .transform([&status] { return status; });
}

std::expected<void, qdmi::Error> qdmi::Job::wait(size_t timeout) {
  return callFunc(dispatch->jobWait, "Failed to wait for the job.", job,
                  timeout);
}

template <typename T>
std::expected<std::vector<T>, qdmi::Error>
qdmi::Job::query_property(QDMI_Job_Property property) const {
  size_t size_ret{};
  if (auto sized = callFunc(dispatch->jobQueryProperty,
                            "Failed to query job property size", job, property,
                            std::size_t{0}, nullptr, &size_ret);
      !sized) {
    return std::unexpected(sized.error());
  }

  std::vector<T> value(size_ret / sizeof(T));
  if (!value.empty()) {
    if (auto queried = callFunc(
            dispatch->jobQueryProperty, "Failed to query job property", job,
            property, size_ret, static_cast<void *>(value.data()), nullptr);
        !queried) {
      return std::unexpected(queried.error());
    }
  }

  return value;
}

std::expected<std::string, qdmi::Error> qdmi::Job::get_id() const {
  return query_property<char>(QDMI_JOB_PROPERTY_ID)
      .transform([](const std::vector<char> &result) {
        return result.empty() ? std::string{} : std::string(result.data());
      });
}

std::expected<QDMI_Program_Format, qdmi::Error>
qdmi::Job::get_program_format() const {
  return query_property<QDMI_Program_Format>(QDMI_JOB_PROPERTY_PROGRAMFORMAT)
      .transform([](const std::vector<QDMI_Program_Format> &result) {
        return result.empty() ? QDMI_PROGRAM_FORMAT_MAX : result[0];
      });
}

std::expected<size_t, qdmi::Error> qdmi::Job::get_num_shots() const {
  return query_property<size_t>(QDMI_JOB_PROPERTY_SHOTSNUM)
      .transform([](const std::vector<size_t> &result) {
        return result.empty() ? size_t{0} : result[0];
      });
}

// Generic template for all result types
template <typename T>
auto qdmi::Job::get_results(QDMI_Job_Result result_type)
    -> std::expected<std::vector<T>, Error> {
  size_t size_ret{};

  if (auto sized = callFunc(dispatch->jobGetResults,
                            "Failed to get the job results size", job,
                            result_type, std::size_t{0}, nullptr, &size_ret);
      !sized) {
    return std::unexpected(sized.error());
  }

  std::vector<T> value(size_ret / sizeof(T));
  if (!value.empty()) {
    if (auto queried =
            callFunc(dispatch->jobGetResults, "Failed to get the job results",
                     job, result_type, size_ret, value.data(), nullptr);
        !queried) {
      return std::unexpected(queried.error());
    }
  }

  return value;
}

// Specialization for string results (handles comma-separated values)
template <>
auto qdmi::Job::get_results<std::string>(QDMI_Job_Result result_type)
    -> std::expected<std::vector<std::string>, Error> {
  auto char_data = get_results<char>(result_type);
  if (!char_data) {
    return std::unexpected(char_data.error());
  }

  if (char_data->empty()) {
    return std::vector<std::string>{};
  }

  std::string values(char_data->data(), char_data->size());
  return splitString(values, ",");
}

std::expected<std::optional<qdmi::JobResultVariant>, qdmi::Error>
qdmi::Job::results(QDMI_Job_Result result_type) {

  if (auto waited = wait(); !waited) {
    return std::unexpected(waited.error());
  }

  // Check if result type is supported. A NOTSUPPORTED answer is not a
  // failure -- it means this device has nothing of that kind to give.
  size_t size_ret{};
  const int status_code =
      dispatch->jobGetResults(job, result_type, 0, nullptr, &size_ret);
  if (status_code == QDMI_ERROR_NOTSUPPORTED) {
    return std::optional<JobResultVariant>{std::nullopt};
  }
  // Any other failure is a real one. It used to be ignored, which meant a
  // faulted device produced a confusing error from the *next* call instead of
  // this one -- the probe swallowed the status that said what went wrong.
  if (status_code != QDMI_SUCCESS) {
    return std::unexpected(
        Error{status_code, "Failed to query job result support: " +
                               std::string(qdmiStatusName(status_code))});
  }

  switch (result_type) {
  case QDMI_JOB_RESULT_SHOTS:
    return get_results<std::string>(result_type)
        .transform([](std::vector<std::string> v) {
          return std::optional<JobResultVariant>{std::move(v)};
        });

  case QDMI_JOB_RESULT_HIST_KEYS: {
    auto keys = get_results<std::string>(QDMI_JOB_RESULT_HIST_KEYS);
    if (!keys) {
      return std::unexpected(keys.error());
    }
    auto values = get_results<size_t>(QDMI_JOB_RESULT_HIST_VALUES);
    if (!values) {
      return std::unexpected(values.error());
    }
    std::map<std::string, size_t> hist;
    for (size_t i = 0; i < keys->size() && i < values->size(); ++i) {
      hist[(*keys)[i]] = (*values)[i];
    }
    return std::optional<JobResultVariant>{std::move(hist)};
  }

  case QDMI_JOB_RESULT_HIST_VALUES: {
    auto values = get_results<size_t>(result_type);
    if (!values) {
      return std::unexpected(values.error());
    }
    std::vector<double> double_values(values->begin(), values->end());
    return std::optional<JobResultVariant>{std::move(double_values)};
  }

  case QDMI_JOB_RESULT_STATEVECTOR_DENSE:
  case QDMI_JOB_RESULT_STATEVECTOR_SPARSE_VALUES: {
    auto values = get_results<double>(result_type);
    if (!values) {
      return std::unexpected(values.error());
    }
    std::vector<std::pair<double, double>> result;
    result.reserve(values->size() / 2);
    for (size_t i = 0; i + 1 < values->size(); i += 2) {
      result.emplace_back((*values)[i], (*values)[i + 1]);
    }
    return std::optional<JobResultVariant>{std::move(result)};
  }

  case QDMI_JOB_RESULT_STATEVECTOR_SPARSE_KEYS: {
    auto keys =
        get_results<std::string>(QDMI_JOB_RESULT_STATEVECTOR_SPARSE_KEYS);
    if (!keys) {
      return std::unexpected(keys.error());
    }
    auto values =
        get_results<double>(QDMI_JOB_RESULT_STATEVECTOR_SPARSE_VALUES);
    if (!values) {
      return std::unexpected(values.error());
    }
    std::map<std::string, std::pair<double, double>> dict;
    for (size_t i = 0, k = 0; i + 1 < values->size(); i += 2, ++k) {
      if (k < keys->size()) {
        dict[(*keys)[k]] = std::make_pair((*values)[i], (*values)[i + 1]);
      }
    }
    return std::optional<JobResultVariant>{std::move(dict)};
  }

  case QDMI_JOB_RESULT_PROBABILITIES_DENSE:
  case QDMI_JOB_RESULT_PROBABILITIES_SPARSE_VALUES:
    return get_results<double>(result_type)
        .transform([](std::vector<double> v) {
          return std::optional<JobResultVariant>{std::move(v)};
        });

  case QDMI_JOB_RESULT_PROBABILITIES_SPARSE_KEYS: {
    auto keys =
        get_results<std::string>(QDMI_JOB_RESULT_PROBABILITIES_SPARSE_KEYS);
    if (!keys) {
      return std::unexpected(keys.error());
    }
    auto values =
        get_results<double>(QDMI_JOB_RESULT_PROBABILITIES_SPARSE_VALUES);
    if (!values) {
      return std::unexpected(values.error());
    }
    std::map<std::string, double> dict;
    for (size_t i = 0; i < keys->size() && i < values->size(); ++i) {
      dict[(*keys)[i]] = (*values)[i];
    }
    return std::optional<JobResultVariant>{std::move(dict)};
  }

  default:
    return std::unexpected(
        Error{QDMI_ERROR_NOTSUPPORTED,
              "Unknown result type: " + std::to_string(result_type)});
  }
}

std::vector<std::string> qdmi::Job::splitString(const std::string &str,
                                                const std::string &delimiter) {
  std::regex regex(delimiter);
  std::sregex_token_iterator it(str.begin(), str.end(), regex, -1);
  std::sregex_token_iterator end;
  return {it, end};
}

template std::expected<std::vector<char>, qdmi::Error>
    qdmi::Job::get_results<char>(QDMI_Job_Result);
template std::expected<std::vector<size_t>, qdmi::Error>
    qdmi::Job::get_results<size_t>(QDMI_Job_Result);
template std::expected<std::vector<double>, qdmi::Error>
    qdmi::Job::get_results<double>(QDMI_Job_Result);

template std::expected<std::vector<char>, qdmi::Error>
    qdmi::Job::query_property<char>(QDMI_Job_Property) const;
template std::expected<std::vector<size_t>, qdmi::Error>
    qdmi::Job::query_property<size_t>(QDMI_Job_Property) const;
template std::expected<std::vector<QDMI_Program_Format>, qdmi::Error>
    qdmi::Job::query_property<QDMI_Program_Format>(QDMI_Job_Property) const;

MQSS_SHIM_NS_END
