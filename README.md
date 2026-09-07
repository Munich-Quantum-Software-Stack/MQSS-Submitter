# MQSS Submitter

The device-access layer of the Munich Quantum Software Stack (MQSS). It owns the QDMI dependency,
and it is the only component that speaks QDMI: everything above it talks to a quantum device
through one QDMI-free interface.

This repository is self-contained: its own `project()`, its own dependency pins
(`cmake/DependenciesVersion.cmake`), its own warnings policy, and its own tests.

## Features

| Header                                     | Contains                                                                                                                                          |
| ------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| `include/mqss/submitter/ISubmitter.h`      | `ISubmitter`, `createSubmitter()`, `DeviceStatus`, `CircuitFormat`, `Histogram`, `Error`, `AbiVersion`, `clientAbiVersion()`, `parseAbiVersion()` |
| `include/mqss/submitter/VersionRegistry.h` | The QDMI-free table of supported QDMI versions and the facts about each one                                                                       |

Those two headers are the entire public surface. Nothing else in this repository may be included
from outside it — in particular `src/qdmi/`, the vendored QDMI C++ wrapper, is on a **private**
include path precisely so that a QDMI type cannot leak into a caller by accident.

Every operation on `ISubmitter` returns `std::expected<T, Error>` — nothing throws — and
`createSubmitter()` checks the QDMI version a deployment declares its driver was built against
before the driver is ever touched (see [The QDMI version contract](#the-qdmi-version-contract)
below).

## Installation

Requires CMake 3.25+ and a C++23 compiler.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
```

`MQSS_SUBMITTER_BUILD_TESTS` (default `ON`) gates `tests/`, including the seven `ExternalProject`
QDMI driver builds the version-matrix tests need — set it `OFF` for a library-only build (e.g. a
`FetchContent` consumer).

To use it in another CMake project, either add it as a subdirectory (`add_subdirectory` or
`FetchContent`) or install it and consume the exported package:

```cmake
find_package(MQSSSubmitter CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE mqss::submitter)
```

## Usage

Open a device with the factory. There is no public constructor, because opening a device can fail
and a constructor has nowhere to report that:

```cpp
#include <mqss/submitter/ISubmitter.h>

auto submitter = mqss::submitter::createSubmitter(
    /*driverName=*/"qdmi_example_driver",
    /*deviceName=*/"C++ Device with 5 qubits", // empty = first available device
    /*deviceId=*/"C++ Device with 5 qubits",   // what the device reports as its id
    /*token=*/"example_token",
    /*driverQdmiVersion=*/"1.3");

if (!submitter) {
  spdlog::error("[{}] {}", mqss::submitter::toString(submitter.error().kind),
                submitter.error().detail);
  return EXIT_FAILURE;
}
```

Then submit work and read the device back. Every operation returns
`std::expected<T, mqss::submitter::Error>` — nothing throws:

```cpp
auto jobId = (*submitter)->submitJob({qirProgram}, /*shots=*/1024,
                                     mqss::submitter::CircuitFormat::QirBaseString);
if (!jobId) { /* Error::Kind::SubmissionFailed */ }

auto histogram = (*submitter)->getJobResultHistogram(*jobId);
// Histogram == vector<optional<map<string, size_t>>>, one entry per circuit.

auto status  = (*submitter)->getDeviceStatus();
auto qubits  = (*submitter)->getDeviceNumQubits();
auto formats = (*submitter)->getDeviceSupportedCircuitFormats();
```

`submitJob()` and `getJobResultHistogram()` are deliberately separate so a caller can put several
jobs in flight before collecting any of them. A job is **consumed** once its result is collected,
so collecting the same id twice returns `Error::Kind::Internal`, not a device failure.

### Error kinds

| Kind               | Means                                                           |
| ------------------ | --------------------------------------------------------------- |
| `DriverNotFound`   | the driver library was absent or would not load                 |
| `AbiMismatch`      | the declared driver QDMI minor is not the one this build speaks |
| `DeviceNotFound`   | no device matched the configured name                           |
| `SubmissionFailed` | the device refused a job                                        |
| `DeviceError`      | the device faulted while working or reporting                   |
| `InvalidArgument`  | a caller-supplied value was malformed                           |
| `Internal`         | an invariant of this layer was violated                         |

`toString(Error::Kind)` names one for a log line.

### The QDMI version contract

`createSubmitter()`'s last argument is the QDMI version the **deployment declares** its driver was
built against, as `major.minor` or `major.minor.patch`. It is compared against `clientAbiVersion()`,
the version this binary compiled against, before the driver is touched.

- **Major and minor are compared; the patch is parsed and ignored.** QDMI guarantees compatibility
  across patch releases within one minor and makes no promise across minors.
- A minor mismatch returns `Error::Kind::AbiMismatch` and the caller is expected to refuse to start.
- **It is a declaration, not a probe.** A deployment that declares the wrong version is not detected,
  and cannot be: a driver built against another minor may export every symbol this build binds while
  having changed one of their signatures, and finding that out would mean making the very call that
  is wrong.

One binary speaks one QDMI version. Running against drivers of several versions means one process per
version. When QDMI's own pure ABI query ships upstream, this can become a real check rather than a
declared one.

## Testing

```bash
ctest --test-dir build --output-on-failure
```

`ISubmitter` is a pure interface, so a consumer can implement it as an in-memory fake with
injectable failures — the only way to cover device faults a real driver will not produce on demand.

`PackageConsumer` (in `tests/package/`) only registers when this is the top-level project: it
installs this build to a scratch prefix and configures a standalone consumer against it with no
QDMI on its include or link path, proving the seam survives an install.

## Project Structure

```
include/mqss/submitter/ISubmitter.h       the public, QDMI-free interface
include/mqss/submitter/VersionRegistry.h  the public, QDMI-free version table
src/AbiVersion.cpp                        clientAbiVersion(), parseAbiVersion(), toString()
src/DriverLibraryPath.*                   resolves a driver name to a loadable library path
src/DriverProbe.*                         probes a loaded driver's declared vs. actual QDMI version
src/QdmiSubmitter.*                       the only concrete ISubmitter; all QDMI<->submitter translation lives here
src/ShimVtable.h                          per-version function-pointer table QdmiShim.cpp fills in
src/qdmi/                                 vendored QDMI C++ wrapper (private; see its own README)
src/shim/                                 per-QDMI-version shims (cmake/QdmiShims.cmake builds one per pinned version)
cmake/DependenciesVersion.cmake           the QDMI version pin table (MQSS_SUBMITTER_QDMI_VERSIONS)
cmake/FindQDMI.cmake                      declares QDMI from that pin and asserts what materialized
cmake/Warnings.cmake                      this project's own warnings policy (mqss_submitter_enable_warnings)
cmake/QdmiShims.cmake                     builds one shim OBJECT library per pinned QDMI version
cmake/QdmiTestDrivers.cmake               builds the seven real driver/device fixtures the tests use
cmake/StageQdmiDriver.cmake               stages one version's built driver/device into a flat test directory
cmake/AuditQdmiIncludes.cmake             gate: no QDMI header may be included outside a shim's namespace guard
cmake/AuditQdmiSymbols.cmake              gate: no shim instantiation may reference a QDMI C symbol directly
cmake/MQSSSubmitterConfig.cmake.in        package config consumed by a downstream find_package(MQSSSubmitter)
docs/qdmi-versions.md                     the authoritative QDMI version-contract reference
tests/unit/                               this project's own tests, including the eight that reach below the ISubmitter seam
tests/package/                            the install/consume acceptance test described above
.github/workflows/ci.yml                  build + test on push/PR, plus a nightly full run of the qdmi-matrix tests
```

The QDMI revision is pinned in `cmake/DependenciesVersion.cmake` as `MQSS_SUBMITTER_QDMI_GIT_TAG`.
When embedded as a `FetchContent` subdirectory, `find_package` / `FetchContent_Declare(MQSSSubmitter)`
must run before any other QDMI-declaring dependency in the same build (FetchContent is
first-declaration-wins), so that this pin — not whichever transitive dependency happens to declare
`qdmi` first — decides the version. `FindQDMI.cmake` asserts at configure time that the populated
source really is the pinned revision.

## Contributing

Formatting and linting run through [pre-commit](https://pre-commit.com/); install the hooks with
`pre-commit install` and run them on demand with `pre-commit run -a`. The same checks, plus the
full build and test matrix, run in CI on every push and pull request (`.github/workflows/ci.yml`).

## License

Apache License 2.0 with LLVM exception — see [LICENSE](LICENSE).
