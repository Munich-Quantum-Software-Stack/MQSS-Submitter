# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this library is

`mqss::submitter` is a C++23 library presenting one stable interface (`Client`, `Driver`, `Device`, `Job`, `Error`, `Capability`) over QDMI, a low-level C driver interface that changes incompatibly between spec versions (7 supported: 1.2.0–1.3.3).

This library's naming is deliberately its own, independent of whatever QDMI's own header or any given vendor calls things: `Driver` (never "backend," "plugin," or "vendor library"), `Device` (never "backend," "machine," or "QPU"), `Site` (never "qubit," "node," or "position" — an individually addressable physical location on a Device), `Operation` (never "gate," "instruction," or "primitive" — one instruction in a Device's native instruction set), `Job` (never "task," "run," or "circuit" — one submitted execution), and `Payload` (never "program" or "circuit" — the opaque bytes a Job executes, which this library never interprets). Keep new public names and docs consistent with this vocabulary even where QDMI's own upstream wording differs.

[`docs/architecture.md`](docs/architecture.md) is a diagram-heavy tour of how the pieces below fit together, [`docs/usage.md`](docs/usage.md) covers consuming the library as a client, and [`docs/adding-a-qdmi-version.md`](docs/adding-a-qdmi-version.md) is the checklist for wiring in a new Spec Version.

## Build, test, check

Native macOS builds are broken (abseil/protobuf ABI mismatch) — always build and test inside the devcontainer:

```sh
docker build -t mqss-submitter-dev -f .devcontainer/Dockerfile .devcontainer
docker run --rm -it -v "$(pwd)":/workspace -w /workspace mqss-submitter-dev
```

Inside the container:

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure         # all tests
ctest --test-dir build -R <TestSuite.TestName>      # single test (gtest_discover_tests names them Suite.Case)
cmake --build build --target check                  # build + full test suite + clang-tidy — what CI runs
pre-commit run --all-files                           # license headers, formatting, spelling
```

First configure fetches QDMI headers for all 7 versions plus the real v1.3.3 example driver/device (test fixtures) from GitHub — expect that to take a while and require network access.

## Architecture

**Public vs. internal headers are physically separate trees, and that split is load-bearing:** `include/mqss/submitter/` holds only the installable public surface and never transitively includes a QDMI header. Every QDMI type, per-version adapter, and `#include "qdmi/..."` lives under `src/internal/`, included via the private `internal/Foo.h` path wired in `src/CMakeLists.txt` — never installed, never reachable from a public header. A caller reading `Client`/`Device`/`Job` cannot tell how many Spec Versions this build supports.

**Version dispatch:** a Driver's exact Spec Version (major.minor.patch) is established once at load time by `establishSpecVersion` ([`src/internal/Bootstrap.h`](src/internal/Bootstrap.h)/`.cpp`), which walks a **frozen bootstrap subset** of 5 QDMI functions assumed signature-stable across all supported versions: `session_alloc` → `set_parameter(TOKEN, "")` → `session_init` → `query_session_property(DEVICES)` → `query_device_property(LIBRARYVERSION)`. That assumption is enforced by `tests/qdmi/BootstrapSubsetSignatureCheck.cpp`, compiled once per vendored version header (`qdmi_bootstrap_subset_signature_checks` target in `tests/CMakeLists.txt`) — a real break there fails the build, not a live call. A second, broader check covers a different risk: shared, non-version-templated code (`Job.cpp`, `Device.cpp`, `Operation.cpp`, `Site.cpp`, `DriverImpl.cpp`, `DeviceProperties.{h,cpp}`, `Bootstrap.cpp`, `PayloadFormat.cpp`) hand-mirrors roughly 70 QDMI enumerator _values_ (as opposed to function signatures) assumed identical across all 7 versions — verified the same way, in `tests/qdmi/MirroredConstantsSignatureCheck.cpp` (`mirrored_constants_signature_checks` target). Enumerators that genuinely vary by version instead live as `AdapterDescriptor` fields, `static_assert`ed per-version in each `AdapterDescriptor_X_Y_Z.cpp`.

Once identified, the version is matched **exactly** (patch included) against `AdapterRegistry` ([`src/internal/AdapterRegistry.h`](src/internal/AdapterRegistry.h)), which resolves to a `Descriptor` produced by that version's `AdapterTraits<SpecVersion>` specialization ([`src/internal/AdapterTraits.h`](src/internal/AdapterTraits.h)). One Adapter class template is shared across versions; only the traits specialization differs, and several specializations derive from one shared base when their QDMI headers are byte-identical (the 1.2.0/1.2.1/1.2.2/1.3.0 family — see [`src/internal/adapters/AdapterDescriptor12Family.h`](src/internal/adapters/AdapterDescriptor12Family.h)). An unregistered or unmatched version is refused with a named `Error`, never approximated with the nearest older Adapter.

**Driver lifecycle:** `DriverImpl` ([`src/internal/DriverImpl.h`](src/internal/DriverImpl.h)/`.cpp`) is the real, `shared_ptr`-managed control block behind a loaded Driver — one QDMI session, one `dlopen` handle, deduplicated by canonical path so the same Driver library is never initialized twice. Every public handle derived from a Driver holds a reference to this control block; the Driver unloads (`session_free`, then `driver_shutdown` if present, then `dlclose`) only when the last such handle is destroyed, regardless of whether the caller's own `Driver` object is still alive.

**Errors:** every fallible call returns `std::expected<T, Error>`; no exceptions cross the public boundary. `Error` is deliberately thin — a domain `ErrorCode` plus an owned message, no raw QDMI status, no Driver identity, since a client only ever loads one Driver.

**Concurrency:** v1 is explicitly single-threaded — no locking, no background polling thread. `wait(timeout)` calls QDMI's own native blocking `QDMI_job_wait` directly, in seconds, with `0` meaning wait indefinitely (QDMI's own convention). This is a deliberate v1 tradeoff of isolation for simplicity: because a Driver's session is serialized, a `wait` call in flight can hold up every other call on that same Driver — including a status check or cancel on a different Job — for up to `timeout`, or indefinitely if `timeout` is `0`. A caller that needs to check on or cancel other Jobs while one is waiting must not share a Driver between them, or must accept that contention.

**Test fixtures:** `tests/fixtures/InstrumentedDriver.cpp` is a hand-written, instrumented Driver double built as a real `dlopen`-loadable module for fault-injection-style tests. `cmake/FetchQDMIExampleDriverFixture.cmake` separately builds the real, vendored QDMI v1.3.3 example driver/device as real shared libraries for happy-path tests (no fakes standing in for the real dlopen/dlsym path) and generates `generated/FixturePaths.h` with both fixtures' build-time paths. `cmake/FetchQDMI.cmake` fetches all 7 supported QDMI header sets as `qdmi::<version>` interface targets.
