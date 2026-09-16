# Usage guide

This walks through consuming `mqss::submitter` as a client, from linking the
library through submitting a Job and reading back its Result forms. For a
picture of how the pieces fit together, see
[`docs/architecture.md`](architecture.md).

## Linking the library

`mqss_submitter` (alias `mqss::submitter`) is a CMake target exposing
`include/` as its public interface; nothing under `src/internal/` is ever
reachable from consuming code, and no QDMI header is ever installed or
exposed. There are three ways to bring it into a consuming build.

If you already vendor the source tree, add it directly:

```cmake
add_subdirectory(path/to/MQSS-Submitter)
target_link_libraries(your_target PRIVATE mqss_submitter)
```

Otherwise let CMake fetch it. Replace `GIT_TAG` with the revision you
actually want -- the value below is a placeholder, and tracking a moving
branch will silently change your build:

```cmake
include(FetchContent)

FetchContent_Declare(
  mqss_submitter
  GIT_REPOSITORY <your-MQSS-Submitter-remote>
  GIT_TAG        <replace-me> # a tag or commit SHA, never a branch name
)
FetchContent_MakeAvailable(mqss_submitter)

target_link_libraries(your_target PRIVATE mqss_submitter)
```

Or, against an installed `mqss-submitter` package (see
[Installing `mqss-submitter`](#installing-mqss-submitter) below), consume it
as a config-file package instead:

```cmake
find_package(mqss-submitter CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE mqss::submitter)
```

`mqss::submitter` also works in the two vendoring modes above -- it is an
`ALIAS` for the same `mqss_submitter` target, so all three modes share one
name.

Two things to budget for on the first configure of the vendored or
`FetchContent` modes:

- `mqss_submitter` fetches the QDMI headers for all 7 supported Spec
  Versions plus the vendored v1.3.3 example Driver used as a test fixture,
  so the first configure needs network access and takes a while. Set
  `-DMQSS_SUBMITTER_BUILD_TESTS=OFF` in a consuming build to skip the test
  suite; the fetched headers are still needed to build the library itself.
- `mqss_submitter` links `mqss::mqss` **publicly**, because `Device.h`'s
  surface reuses the `mqss.protocol.v1` enums (`BackendStatus`,
  `CircuitFormat`). That target comes along with the fetch; you do not
  declare it yourself.

```cpp
#include <mqss/submitter/Client.h>
```

## Build-time options

These are plain `option()`s read once, when `mqss-submitter`'s own
`CMakeLists.txt` first runs -- set them as cache variables (`-D<name>=<value>`
on the command line, or `set(<name> <value> CACHE BOOL "" FORCE)`) _before_
your `add_subdirectory`/`FetchContent_MakeAvailable` call. They have no
effect against an already-installed package -- an install is a fixed,
already-built artifact.

| Option                       | Default | Effect                                                                                                                                             |
| ---------------------------- | ------- | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| `MQSS_SUBMITTER_BUILD_TESTS` | `ON`    | Builds `mqss_submitter_tests` and fetches GoogleTest plus the vendored v1.3.3 example Driver/Device test fixture. Neither is installed.            |
| `MQSS_SUBMITTER_BUILD_TOOLS` | `ON`    | Builds `mqss-submitter-probe` and `mqss_submitter_device_check` (see below). Neither is installed by `mqss-submitter`'s own `cmake/install.cmake`. |

A third option, `MQSS_ENABLE_RABBITMQ_TRANSPORT`, belongs to the MQSS
Integration & Deployment Framework (`mqss::mqss`), not to this library.
`mqss-submitter`'s own fetch of that framework forces it `OFF` (this library
only needs `mqss::CircuitFormat`), so it is irrelevant unless _your own_
project fetches that framework itself under a different `FetchContent` name
before pulling in `mqss-submitter` -- in that case `mqss-submitter` defers to
your existing `mqss::mqss` target entirely and whatever transport setting you
chose for it applies (see [Dependencies](#dependencies) below for what that
setting requires on the system).

## Installing `mqss-submitter`

Prerequisites: CMake >= 3.40, a C++23 compiler (see [Dependencies](#dependencies)).

```sh
cmake -S . -B build -G Ninja \
  -DMQSS_SUBMITTER_BUILD_TESTS=OFF -DMQSS_SUBMITTER_BUILD_TOOLS=OFF
cmake --build build
cmake --install build --prefix /path/to/prefix
```

The MQSS Integration & Deployment Framework is fetched and
`add_subdirectory`'d into this same build (unless a parent project already
provides `mqss::mqss` -- see [Build-time options](#build-time-options)
above), so this one `cmake --install` also installs its targets into the
same prefix; you do not install it separately.

What ends up under `/path/to/prefix`:

| Path                                                              | Contents                                                                                                                                                                                                     |
| ----------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `include/mqss/submitter/*.h`                                      | This library's public headers -- the entire consumer-facing surface.                                                                                                                                         |
| `<libdir>/libmqss_submitter.a`                                    | The static library. Self-contained: every Adapter for all 7 supported QDMI Spec Versions is already compiled in, so nothing further needs linking beyond `mqss::mqss` and the system dynamic-loader library. |
| `<libdir>/cmake/mqss-submitter/mqss-submitterConfig.cmake`        | `find_package(mqss-submitter CONFIG)`'s entry point; also `find_dependency(mqss)`s the framework.                                                                                                            |
| `<libdir>/cmake/mqss-submitter/mqss-submitterConfigVersion.cmake` | Version compatibility check (`SameMajorVersion`).                                                                                                                                                            |
| `<libdir>/cmake/mqss-submitter/mqss-submitterTargets*.cmake`      | The exported `mqss::submitter` imported target.                                                                                                                                                              |
| `include/mqss/...`, `<libdir>/cmake/mqss/...`                     | The MQSS Integration & Deployment Framework's own headers and package, installed alongside as described above.                                                                                               |

(`<libdir>` is `CMAKE_INSTALL_LIBDIR`, typically `lib`.)

To consume the result from elsewhere, point `CMAKE_PREFIX_PATH` (or
`mqss-submitter_DIR`/`mqss_DIR` individually) at that prefix, then use the
`find_package` snippet under [Linking the library](#linking-the-library)
above.

## Dependencies

| Dependency                                             | Fetched automatically?                                                                                                                                                                                                                                                    | Installed alongside `mqss-submitter`?   |
| ------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------- |
| QDMI headers (all 7 supported Spec Versions)           | Yes, via `FetchContent` on first configure. Header-only, build-time only.                                                                                                                                                                                                 | No -- never installed or exposed.       |
| v1.3.3 example Driver/Device (test fixture)            | Yes, via `FetchContent`, only when `MQSS_SUBMITTER_BUILD_TESTS=ON`.                                                                                                                                                                                                       | No.                                     |
| GoogleTest                                             | Yes, via `FetchContent`, only when `MQSS_SUBMITTER_BUILD_TESTS=ON`.                                                                                                                                                                                                       | No.                                     |
| MQSS Integration & Deployment Framework (`mqss::mqss`) | Yes, via `FetchContent`, unless a parent project already provides `mqss::mqss` under its own `FetchContent` name (deferred to instead).                                                                                                                                   | Yes -- into the same prefix, see above. |
| Protobuf                                               | No -- must already be on the system (development package); required by the Framework's own `find_package(Protobuf REQUIRED)`.                                                                                                                                             | N/A (system dependency).                |
| Boost + a RabbitMQ client library                      | No -- only needed if the Framework's `MQSS_ENABLE_RABBITMQ_TRANSPORT` is left `ON`, which `mqss-submitter`'s own fetch never does (see [Build-time options](#build-time-options)). Only relevant if your own project fetches the Framework itself with that transport on. | N/A (system dependency).                |
| A C++23 compiler, CMake >= 3.40                        | No -- must already be on the system.                                                                                                                                                                                                                                      | N/A (system dependency).                |

`Client`, `Driver`, `Device`, `Job`, `Error` and `Capability` are the entire
public surface; a consumer never sees which of the 7 supported QDMI Spec
Versions the Driver it loaded actually is.

## The five-minute walkthrough

Every fallible call returns `std::expected<T, Error>` — no exceptions cross
the public boundary. The pattern throughout is: call, check
`.has_value()` (or use `.value()`/`.error()` once you've checked), proceed.

```cpp
#include <mqss/submitter/Client.h>

using namespace mqss::submitter;

Client client;

// Name the Driver and Device up front, and open the Device directly.
auto device = client.openDevice("/path/to/libqdmi_example_driver.so",
                                 "example_device", SessionConfig{},
                                 DeviceConfig{});
if (!device) {
  // device.error().code(), device.error().message()
  return;
}

std::vector<std::byte> payload = /* ... */;
auto job = device->submitJob(JobRequest{
    .format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
    .payload = payload,
    .numShots = 1000,
});
if (!job) return;

auto finalStatus = job->wait(std::chrono::seconds(30));
if (!finalStatus) return; // e.g. ErrorCode::Timeout

auto counts = job->counts();
if (!counts) return;
for (const auto &[bitstring, shots] : *counts) {
  // ...
}
```

`Device::submitJob(JobRequest)` is `createJob(request)` followed by
`submit()`, in one call -- the common case. When you need to inspect or
adjust the Job before submitting (e.g. to feed it into
`Device::createBatchJob`), use the staged flow instead:

```cpp
auto job = device->createJob();
if (!job) return;

if (auto ok = job->setPayload(mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
                               payload);
    !ok) {
  return;
}
if (auto ok = job->setNumShots(1000); !ok) return;
if (auto ok = job->submit(); !ok) return;
```

`Device::createJob(JobRequest)` sits between the two: it sets the Payload
and shot count but does not submit, so the resulting Job can still be
inspected or handed to `createBatchJob` before being submitted.

`Job::wait` calls QDMI's own native blocking `QDMI_job_wait` directly, in
seconds; `std::chrono::seconds(0)` waits indefinitely, matching QDMI's own
zero-means-infinite convention. Because a Driver's Session is serialized, a
call in flight here can hold up every other call on that same Driver --
including cancelling a different Job -- for up to `timeout`, or
indefinitely if `timeout` is zero. This is a deliberate v1 tradeoff of
isolation for simplicity; a caller that needs another Job on the same
Driver to stay responsive while one is waiting should not overlap the two.

## Two ways to reach a Device

- **`Client::openDevice(driverPath, deviceName, sessionConfig,
deviceConfig)`** — the common case: load the Driver and open one named
  Device in one call.
- **`Client::loadDriver(driverPath, sessionConfig)`**, then
  **`Driver::devices()`** — when you need to enumerate every Device a Driver
  reports before picking one (e.g. an unfamiliar Driver, or a Driver that
  reports several Devices).

Both paths load through the same `DriverImpl` control block; loading the
same canonical Driver path twice reuses the existing control block rather
than initializing the underlying QDMI session again -- `sessionConfig` is
**not applied** on that second call, credentials included, since the
session it already established is not re-parameterized. A second
`loadDriver`/`openDevice` call with different credentials for an
already-loaded Driver path therefore silently keeps running on the first
call's credentials.

## Session parameters

`SessionConfig` carries the QDMI session's authentication parameters --
`token`, `authFile`, `authUrl`, `username`, `password`, `projectId` -- each
set only when supplied, except `token`, which always defaults to an empty
string (some Drivers refuse `session_init` without one having been set at
all, even empty). They belong on `SessionConfig`, not `DeviceConfig`,
because they configure the one session a Driver's handle shares across
every Device opened on it, not the individual Device. None of these are
ever echoed back through any accessor, logged, or placed in an `Error`.

```cpp
auto device = client.openDevice(driverPath, "example_device",
                                 {.token = "my-token", .username = "alice"},
                                 {});
```

## Targeting different QDMI Spec Versions

This library's entire reason to exist is that QDMI's Spec changes
incompatibly between versions (function signatures, enum values, which
functions exist at all), while presenting one interface regardless. As a
client, you generally don't need to know or care which of the 7 supported
Spec Versions a given Driver implements — but three things follow from how
that's handled:

1. **The version is identified automatically, exactly.** When you call
   `loadDriver`/`openDevice`, this library walks the Driver's frozen
   bootstrap subset, parses its reported version as strict semver, and
   matches it exactly (`major.minor.patch`, patch included) against the 7
   versions in `mqss::submitter::SupportedSpecVersions`
   ([`Version.h`](../include/mqss/submitter/Version.h)). A Driver whose
   version isn't registered is refused with a named `Error`, never silently
   handled by the nearest older version's logic. See
   [`docs/architecture.md`](architecture.md#driver-load-version-bootstrap-and-adapter-dispatch)
   for the sequence.

2. **Feature availability differs by version — probe it, don't assume it.**
   Some capabilities only exist on newer Spec Versions. Check with
   `Device::supports(Capability)` before relying on one:

   ```cpp
   if (device->supports(Capability::Reattachment)) {
     auto job = device->retrieveJob(previousJobId);
   }
   ```

   | `Capability`                           | Present since | Absent-version behavior   |
   | -------------------------------------- | ------------- | ------------------------- |
   | `Reattachment` (`Device::retrieveJob`) | 1.3.3         | `ErrorCode::NotSupported` |
   | `BatchJobs` (`Device::createBatchJob`) | 1.3.1         | `ErrorCode::NotSupported` |
   | `QueuePosition` (`Job::queuePosition`) | 1.3.3         | `ErrorCode::NotSupported` |
   | `QueueLength` (`Device::queueLength`)  | 1.3.3         | `ErrorCode::NotSupported` |

   Calling a version-gated accessor on a Device whose Spec Version doesn't
   support it always returns `ErrorCode::NotSupported` rather than
   crashing, returning garbage, or silently no-op'ing.

3. **Multiple incompatible versions coexist in one process, at the same
   time.** Nothing about loading a 1.2.0 Driver and a 1.3.3 Driver in
   the same process requires special handling on your part — each `Driver`
   handle's Adapter is resolved independently, and no global/static state
   in this library leaks between them.

If you need to know exactly which version you got (for logging, telemetry,
or a compatibility warning), read it back:

```cpp
auto libVersion = device->libraryVersion(); // e.g. "1.3.3"
```

## Error handling

Every `Error` carries a stable `ErrorCode` (`NotFound`, `InvalidArgument`,
`NotSupported`, `BadState`, `Timeout`, `PermissionDenied`, ... — see
[`Error.h`](../include/mqss/submitter/Error.h)) plus an owned, human-readable
message. `Error` deliberately does not carry raw QDMI status codes or Driver
identity — a client only ever loads one Driver per handle, so that identity
is already implicit in which handle failed.

```cpp
if (!result) {
  switch (result.error().code()) {
    case ErrorCode::NotSupported: /* feature unavailable on this version */ break;
    case ErrorCode::Timeout:      /* Job::wait's deadline elapsed */ break;
    case ErrorCode::BadState:     /* e.g. mutating a re-attached Job */ break;
    default: /* result.error().message() has the detail */ break;
  }
}
```

## Probing a Driver from the command line

`mqss-submitter-probe` loads any Driver library, walks every Device it
reports and every call on the public interface, and writes a Markdown report
saying what is supported, what is unsupported on that Driver's Spec Version,
and what failed. It is a hand-run diagnostic — a completed run always exits
`0`, because unsupported and failing calls are the report's content rather
than the tool's failure.

```sh
cmake --build build --target mqss-submitter-probe
./build/tools/probe/mqss-submitter-probe /path/to/libyour_driver.so
```

| Option                     | Meaning                                                                                                                                                                                        |
| -------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `--token <string>`         | Session TOKEN every Device is opened with. Non-empty by default, since some Drivers grant only READONLY access for an empty TOKEN and would then refuse the whole Job interface.               |
| `--device <name>`          | Probe only the named Device instead of every Device the Driver reports.                                                                                                                        |
| `--timeout-s <number>`     | Deadline handed to `Job::wait`, in seconds. `0` waits indefinitely. Default `5`.                                                                                                               |
| `--shots <number>`         | Shot count set on every submitted Job. Default `100`.                                                                                                                                          |
| `--custom-property N:type` | Probe `Device::customProperty<type>(N)`; repeatable, `type` is `string`, `uint64` or `double`. Without it the call is reported `skipped` — the probe cannot guess a Driver's property indices. |
| `--out <path>`             | Write the report to a file instead of stdout.                                                                                                                                                  |

The probe **submits real Jobs**, including one it immediately cancels, using
a bell-state Payload embedded in the binary as QASM3, QASM2 or QIR —
whichever the Device's `supportedPayloadFormats()` reports first, in that
order. A Device supporting none of them has its Job rows reported `skipped`.

Drivers that read their Device configuration from `$QDMI_CONF` need that set
in the environment before the probe runs.

Build the library with `-DMQSS_SUBMITTER_BUILD_TOOLS=OFF` to skip the tool.

## Manually checking a Device

`mqss_submitter_device_check` is a one-off manual diagnostic for a QDMI
Device itself: it `dlopen`/`dlsym`s a Device library's `QDMI_device_*`
symbols directly and drives session-alloc, property-query, job-submit and
get-counts, bypassing both this library and the QDMI Driver interface
entirely. Use it to tell whether a problem lives in the Device, in a Driver,
or in this library. It is not wired into `ctest` or the `check` target — run
it by hand.

```sh
cmake --build build --target mqss_submitter_device_check
./build/tools/device/mqss_submitter_device_check \
    [device-path] [device-prefix] [token] [base-url]
```

All four arguments are optional and default to the CMake-configured example
Device fixture (`device-path`, `device-prefix`), `"device-check"` (`token`),
and empty (`base-url`) respectively. `device-prefix` is the symbol prefix the
Device's `QDMI_device_*` functions are exported under (e.g. `CXX` for
`CXX_QDMI_device_initialize`), set by that Device's own build, not something
you can guess from its path.

Build the library with `-DMQSS_SUBMITTER_BUILD_TOOLS=OFF` to skip this tool
too.

## Building and running the test suite

See the top-level [`README.md`](../README.md) for build, test and check
instructions.
