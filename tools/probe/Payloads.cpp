/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "probe/Payloads.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <mqss/protocol/v1/messages.pb.h>
#include <string_view>
#include <vector>

namespace mqss::submitter::probe {
namespace {

using mqss::protocol::v1::CircuitFormat;

constexpr std::string_view kBellStateQasm3 = R"(OPENQASM 3.0;
include "stdgates.inc";
qubit[2] q;
bit[2] c;
h q[0];
cx q[0], q[1];
c[0] = measure q[0];
c[1] = measure q[1];
)";

constexpr std::string_view kBellStateQasm2 = R"(OPENQASM 2.0;
include "qelib1.inc";
qreg q[2];
creg c[2];
h q[0];
cx q[0],q[1];
measure q[0] -> c[0];
measure q[1] -> c[1];
)";

constexpr std::string_view kBellStateQir = R"(; ModuleID = 'bell-state'
source_filename = "bell-state"

%Qubit = type opaque
%Result = type opaque

define void @bell-state() #0 {
entry:
  call void @__quantum__rt__initialize(i8* null)
  call void @__quantum__qis__h__body(%Qubit* null)
  call void @__quantum__qis__cnot__body(%Qubit* null, %Qubit* inttoptr (i64 1 to %Qubit*))
  call void @__quantum__qis__mz__body(%Qubit* null, %Result* null)
  call void @__quantum__qis__mz__body(%Qubit* inttoptr (i64 1 to %Qubit*), %Result* inttoptr (i64 1 to %Result*))
  call void @__quantum__rt__array_record_output(i64 2, i8* null)
  call void @__quantum__rt__result_record_output(%Result* null, i8* null)
  call void @__quantum__rt__result_record_output(%Result* inttoptr (i64 1 to %Result*), i8* null)
  ret void
}

declare void @__quantum__rt__initialize(i8*)
declare void @__quantum__qis__h__body(%Qubit*)
declare void @__quantum__qis__cnot__body(%Qubit*, %Qubit*)
declare void @__quantum__qis__mz__body(%Qubit*, %Result* writeonly) #1
declare void @__quantum__rt__array_record_output(i64, i8*)
declare void @__quantum__rt__result_record_output(%Result*, i8*)

attributes #0 = { "entry_point" "num_required_qubits"="2" "num_required_results"="2" "output_labeling_schema" "qir_profiles"="custom" }
attributes #1 = { "irreversible" }

!llvm.module.flags = !{!0, !1, !2, !3}

!0 = !{i32 1, !"qir_major_version", i32 1}
!1 = !{i32 7, !"qir_minor_version", i32 0}
!2 = !{i32 1, !"dynamic_qubit_management", i1 false}
!3 = !{i32 1, !"dynamic_result_management", i1 false}
)";

std::vector<std::byte> toBytes(std::string_view text) {
  std::vector<std::byte> bytes(text.size());
  std::ranges::transform(text, bytes.begin(), [](const char character) {
    return static_cast<std::byte>(character);
  });
  return bytes;
}

struct Candidate {
  CircuitFormat format;
  std::string_view payload;
};

// Preference order, best first: the probe wants the most widely understood
// textual format a Device will accept.
constexpr std::array kCandidates{
    Candidate{CircuitFormat::CIRCUIT_FORMAT_QASM3, kBellStateQasm3},
    Candidate{CircuitFormat::CIRCUIT_FORMAT_QASM2, kBellStateQasm2},
    Candidate{CircuitFormat::CIRCUIT_FORMAT_QIR, kBellStateQir},
    Candidate{CircuitFormat::CIRCUIT_FORMAT_QIRBASESTRING, kBellStateQir},
    Candidate{CircuitFormat::CIRCUIT_FORMAT_QIRADAPTIVESTRING, kBellStateQir},
};

} // namespace

std::string_view formatName(const CircuitFormat format) {
  std::string_view name = CircuitFormat_Name(format);
  constexpr std::string_view kPrefix = "CIRCUIT_FORMAT_";
  if (name.starts_with(kPrefix)) {
    name.remove_prefix(kPrefix.size());
  }
  return name;
}

std::optional<SelectedPayload>
selectPayload(const std::span<const CircuitFormat> supportedFormats) {
  for (const Candidate &candidate : kCandidates) {
    const bool supported =
        std::ranges::find(supportedFormats, candidate.format) !=
        supportedFormats.end();
    if (supported) {
      return SelectedPayload{.format = candidate.format,
                             .bytes = toBytes(candidate.payload),
                             .formatName =
                                 std::string(formatName(candidate.format))};
    }
  }
  return std::nullopt;
}

} // namespace mqss::submitter::probe
