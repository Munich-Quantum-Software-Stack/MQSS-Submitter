# Usage guide

This walks through consuming `mqss::submitter` as a client, from linking the
library through submitting a Job and reading back its results. For a
picture of how the pieces fit together, see
[`docs/architecture.md`](architecture.md).

## Linking the library

`mqss_submitter` (alias `mqss::submitter`) is a CMake target whose public
interface is `include/mqss/submitter/`: `Client`, `Driver`, `Device`, `Site`,
`Operation`, `Job`, `Error`, `Capability`, `ScaledValue`, and `SpecVersion`.
That interface is the same whichever of the 7 supported QDMI Spec Versions a
Driver implements. Nothing under `src/internal/` is reachable from consuming
code, and no QDMI header is installed or exposed. There are three ways to
bring the library into a consuming build.

If you already vendor the source tree, add it directly:

```cmake
add_subdirectory(path/to/MQSS-Submitter)
target_link_libraries(your_target PRIVATE mqss_submitter)
```

Otherwise let CMake fetch it. Replace `GIT_TAG` with the revision you want.
The value below is a placeholder, and tracking a moving branch silently
changes your build:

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

`mqss::submitter` also works in the two vendoring modes above: it is an
`ALIAS` for the same `mqss_submitter` target, so all three modes share one
name.

Two things to budget for on the first configure of the vendored or
`FetchContent` modes:

- `mqss_submitter` fetches QDMI for all 7 supported Spec Versions and, with
  the tests on, builds each version's example Driver and Device as test
  fixtures, so the first configure needs network access and takes a while.
  Set `-DMQSS_SUBMITTER_BUILD_TESTS=OFF` in a consuming build to skip the
  test suite, and set `-DMQSS_SUBMITTER_BUILD_TOOLS=OFF` with it: the
  diagnostic tools' Device checker needs a test fixture, so configuring with
  the tools on and the tests off fails. The QDMI headers are still needed to
  build the library itself.
- `mqss_submitter` links `mqss::mqss` **publicly**, because `Device.h`'s
  surface reuses the `mqss.protocol.v1` enums (`BackendStatus`,
  `CircuitFormat`). That target comes along with the fetch; you do not
  declare it yourself.

```cpp
#include <mqss/submitter/Client.h>
```

## Build-time options

These are plain `option()`s read once, when `mqss-submitter`'s own
`CMakeLists.txt` first runs. Set them as cache variables (`-D<name>=<value>`
on the command line, or `set(<name> <value> CACHE BOOL "" FORCE)`) _before_
your `add_subdirectory`/`FetchContent_MakeAvailable` call. They have no
effect on an installed package, which is already built.

| Option                        | Default                                                                 | Effect                                                                                                                                                                                                                   |
| ----------------------------- | ----------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `MQSS_SUBMITTER_BUILD_TESTS`  | `ON`                                                                    | Builds `mqss_submitter_tests`, fetches GoogleTest, and builds each Spec Version's QDMI example Driver/Device as a test fixture. None of these is installed.                                                              |
| `MQSS_SUBMITTER_BUILD_TOOLS`  | `ON`                                                                    | Builds `mqss-submitter-probe` and `mqss_submitter_device_check` (see below). Neither is installed by `mqss-submitter`'s own `cmake/install.cmake`.                                                                       |
| `MQSS_SUBMITTER_BUILD_DRIVER` | `ON` for a top-level build, `OFF` via `add_subdirectory`/`FetchContent` | Builds the `mqss-qdmi-driver` QDMI Driver (see [The mqss-qdmi-driver QDMI Driver](#the-mqss-qdmi-driver-qdmi-driver)), and, with the tests on, its tests and test device libraries. Installed as the `driver` component. |

One more option, `MQSS_ENABLE_RABBITMQ_TRANSPORT`, belongs to the MQSS
Integration & Deployment Framework (`mqss::mqss`), not to this library.
`mqss-submitter`'s own fetch of that framework forces it `OFF`, because this
library only needs the framework's `mqss.protocol.v1` enums. The option
matters only if _your own_ project fetches that framework under a different
`FetchContent` name before pulling in `mqss-submitter`. In that case
`mqss-submitter` uses your existing `mqss::mqss` target as is, with whatever
transport setting you chose for it (see [Dependencies](#dependencies) below
for what that setting requires on the system).

## Installing `mqss-submitter`

Prerequisites: CMake >= 3.31, a C++23 compiler (see [Dependencies](#dependencies)).

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_INSTALL_PREFIX=/path/to/prefix \
  -DMQSS_SUBMITTER_BUILD_TESTS=OFF -DMQSS_SUBMITTER_BUILD_TOOLS=OFF
cmake --build build
cmake --install build
```

Set the install prefix at configure time: the optional Driver embeds its
default config path in the binary. Changing only `cmake --install --prefix`
relocates files without updating that path; use `$QDMI_CONF` if relocating.

The MQSS Integration & Deployment Framework is fetched and
`add_subdirectory`'d into this same build (unless a parent project already
provides `mqss::mqss`; see [Build-time options](#build-time-options)
above), so this one `cmake --install` also installs its targets into the
same prefix; you do not install it separately.

What ends up under `/path/to/prefix`:

| Path                                                                     | Contents                                                                                                                                                                                                     |
| ------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `include/mqss/submitter/*.h`                                             | This library's public headers: the entire consumer-facing surface.                                                                                                                                           |
| `<libdir>/libmqss_submitter.a`                                           | The static library. Self-contained: every Adapter for all 7 supported QDMI Spec Versions is already compiled in, so nothing further needs linking beyond `mqss::mqss` and the system dynamic-loader library. |
| `<libdir>/cmake/mqss-submitter/mqss-submitterConfig.cmake`               | `find_package(mqss-submitter CONFIG)`'s entry point; also `find_dependency(mqss)`s the framework.                                                                                                            |
| `<libdir>/cmake/mqss-submitter/mqss-submitterConfigVersion.cmake`        | Version compatibility check (`SameMajorVersion`).                                                                                                                                                            |
| `<libdir>/cmake/mqss-submitter/mqss-submitterTargets*.cmake`             | The exported `mqss::submitter` imported target.                                                                                                                                                              |
| `<libdir>/mqss-qdmi-driver/libmqss_qdmi_driver_v1_3_2.so`, `…_v1_3_3.so` | The `mqss-qdmi-driver` binaries, one per QDMI Spec Version. Install component `driver`.                                                                                                                      |
| `etc/mqss-qdmi-driver/qdmi.conf.example`                                 | A commented example Driver config (`<sysconfdir>`). A real `qdmi.conf` is never installed. Component `driver`.                                                                                               |
| `<libdir>/cmake/mqss-submitter/mqss-submitter-driverTargets*.cmake`      | The imported `mqss::qdmi_driver_v1_3_2`/`_v1_3_3` targets. Component `driver`.                                                                                                                               |
| `include/mqss/...`, `<libdir>/cmake/mqss/...`                            | The MQSS Integration & Deployment Framework's own headers and package, installed alongside as described above.                                                                                               |

(`<libdir>` is `CMAKE_INSTALL_LIBDIR`, typically `lib`.)

`cmake --install build` installs every component. `--component Unspecified`
installs the library and its package config without the Driver, and
`--component driver` installs only the Driver binaries and the example
config. Those two are used by path, without `find_package`.
`find_package(mqss-submitter)` needs the `Unspecified` component, and
`COMPONENTS driver` also needs `driver`:

```cmake
find_package(mqss-submitter CONFIG REQUIRED COMPONENTS driver)
target_compile_definitions(
  my_app PRIVATE MQSS_DRIVER="$<TARGET_FILE:mqss::qdmi_driver_v1_3_3>")
```

With `OPTIONAL_COMPONENTS driver` instead, `mqss-submitter_driver_FOUND`
says whether the Driver is installed.

To consume the result from elsewhere, point `CMAKE_PREFIX_PATH` (or
`mqss-submitter_DIR`/`mqss_DIR` individually) at that prefix, then use the
`find_package` snippet under [Linking the library](#linking-the-library)
above.

## Dependencies

| Dependency                                             | Fetched automatically?                                                                                                                                                                                                                                                  | Installed alongside `mqss-submitter`?  |
| ------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------- |
| QDMI headers (all 7 supported Spec Versions)           | Yes, via `FetchContent` on first configure. Header-only, build-time only.                                                                                                                                                                                               | No, never installed or exposed.        |
| QDMI example Driver/Device (test fixtures)             | Built from the fetched QDMI sources for every Spec Version, only when `MQSS_SUBMITTER_BUILD_TESTS=ON`.                                                                                                                                                                  | No.                                    |
| GoogleTest                                             | Yes, via `FetchContent`, only when `MQSS_SUBMITTER_BUILD_TESTS=ON`.                                                                                                                                                                                                     | No.                                    |
| MQSS Integration & Deployment Framework (`mqss::mqss`) | Yes, via `FetchContent`, unless a parent project already provides `mqss::mqss` under its own `FetchContent` name (deferred to instead).                                                                                                                                 | Yes, into the same prefix (see above). |
| Protobuf                                               | No. Must already be on the system (development package); required by the Framework's own `find_package(Protobuf REQUIRED)`.                                                                                                                                             | N/A (system dependency).               |
| Boost + a RabbitMQ client library                      | No. Only needed if the Framework's `MQSS_ENABLE_RABBITMQ_TRANSPORT` is left `ON`, which `mqss-submitter`'s own fetch never does (see [Build-time options](#build-time-options)). Only relevant if your own project fetches the Framework itself with that transport on. | N/A (system dependency).               |
| A C++23 compiler, CMake >= 3.31                        | No. Must already be on the system.                                                                                                                                                                                                                                      | N/A (system dependency).               |

## The five-minute walkthrough

Every fallible call returns `std::expected<T, Error>`. Nothing is thrown
across the public boundary except `std::bad_alloc`: the library does not turn
resource exhaustion into an `Error`. The pattern throughout is: call, check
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
const JobRequest request{
    .format = mqss::protocol::v1::CIRCUIT_FORMAT_QASM2,
    .payload = payload,
    .numShots = 1000,
};
auto job = device->submitJob(request);
if (!job) return;

auto finalStatus = job->wait(std::chrono::seconds(30));
if (!finalStatus) return; // e.g. ErrorCode::Timeout
if (*finalStatus != JobStatus::Done) return; // canceled or failed

auto counts = job->counts();
if (!counts) return;
for (const auto &[bitstring, shots] : *counts) {
  // ...
}
```

`Device::submitJob(JobRequest)` creates, configures and submits a Job in one
call, which covers the common case. On a Device without Child Devices it is
`createJob(request)` followed by `submit()`; on a Parent Device it may run the
Job on a Child Device instead (see [Child Devices](#child-devices)), and
`job->workflow()` says which workflow ran. `submit()` on a Job whose Payload
is not set, or whose most recent `setPayload` failed, is `BadState` without
reaching the Driver. When you need to inspect or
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

For textual Payload formats (QASM2, QASM3, QIRBASESTRING,
QIRADAPTIVESTRING and IQMJSON), the library appends a terminating NUL
byte if the Payload is nonempty and not already NUL-terminated.
Empty and non-textual Payloads are passed through unchanged.
The caller's Payload is not modified.

`Job::wait` calls QDMI's own native blocking `QDMI_job_wait` directly, in
seconds; `std::chrono::seconds(0)` waits indefinitely, matching QDMI's own
zero-means-infinite convention. It blocks the calling thread. The library
provides no locking or background polling, so call it from one thread at a
time: while a `wait` is in flight, no other call can run, including
cancelling a different Job on the same Driver, for up to `timeout`, or
indefinitely if `timeout` is zero. Loading the same Driver again does not
help: it shares the loaded Driver's session. To keep other Jobs responsive,
poll `Job::status()` or use finite waits and handle `ErrorCode::Timeout`
between other calls. A successful `wait()` returns the Job's status; check
for `JobStatus::Done` before reading results.

## Two ways to reach a Device

- **`Client::openDevice(driverPath, deviceName, sessionConfig, deviceConfig)`**
  loads the Driver and opens one named Device in one call. This is the
  common case.
- **`Client::loadDriver(driverPath, sessionConfig)`**, then
  **`Driver::devices()`**, lets you enumerate every Device a Driver reports
  before picking one (e.g. an unfamiliar Driver, or a Driver that reports
  several Devices).

Both paths load a Driver the same way. Loading the same canonical Driver path
twice reuses the already-loaded Driver instead of initializing its QDMI
session again, so `sessionConfig` is **not applied** on the second call,
credentials included. A second `loadDriver`/`openDevice` call with different
credentials for an already-loaded Driver path therefore silently keeps
running on the first call's credentials.

## Child Devices

A Device may be a **Parent Device** that manages **Child Devices**, for
example the cores of a multicore Device. A Child Device shares its Parent
Device's Driver and Spec Version.

- **Discovery happens once, at load** (QDMI 1.3.1 and later). For each
  Device, the library reads `QDMI_DEVICE_PROPERTY_CHILDDEVICES` and accepts
  the list only if it satisfies all four parts of the **Child Device rule**:
  1. the list holds client `QDMI_Device` handles;
  2. every handle in it is also listed in the Driver's `DEVICES`;
  3. the list is well formed: its size is a multiple of the handle size and
     the same on both reads, and it holds no null, repeated, or self handle
     and no handle that `DEVICES` lists twice;
  4. the hierarchy is one level deep, with one parent per child: no listed
     Device is also claimed by another valid list or has Child Devices of
     its own.

  The library checks the rule by comparing pointers and never passes an
  unverified handle to QDMI.

- **`Driver::devices()`** returns top-level Devices only.
- **`Device::children()`** returns the Child Devices, in the Driver's order.
  An empty result means no children. It returns an `Error` in three cases:
  - `NotSupported` before 1.3.1;
  - `NotSupported` when this Device's list breaks the rule. The message
    names the part it broke (for example `rule part 3: …`);
  - the mapped error when the Driver's `CHILDDEVICES` query itself failed.

  Discovery runs once, at load, so `children()` never queries the Driver
  again. A failed or rejected list is stored and returned by every call. The
  Driver still loads, and the Device's other calls are unaffected. Reloading
  the Driver is the only way to discover children again.

- **`Client::openDevice`** finds a Child Device by name, too. A name that
  more than one Device reports is `InvalidArgument`.
- A Child Device and its Jobs keep the Driver loaded, even after the Parent
  Device handle is gone.

`parent.submitJob(request)` places the Job for you. It tries these workflows
in order until one submits:

1. **`ChildBatch`**: a member Job on the first Child Device, in a batch Job on
   the Parent Device that holds only that member Job.
2. **`ChildStandalone`**: one Job on the first Child Device.
3. **`Standalone`**: one Job on the Parent Device itself.

A failure before the submit call moves on to the next workflow, and so does a
submit refused with `NotSupported`, `InvalidArgument` or `NotImplemented`. Any
other submit error stops the chain, because the Device may already have
accepted the Job and a second submit could run the Payload twice. When every
workflow fails, the `Error` carries the first workflow's code, or the
stopping submit's, and its message names each workflow tried or skipped, its
Devices, the failing stage and its error.

Choose a placement with the second argument:

```cpp
auto anywhere = parent.submitJob(request);                    // Placement::Auto()
auto onParent = parent.submitJob(request, Placement::Self()); // Standalone only
auto onCore = parent.submitJob(request, Placement::On(children->at(1)));
```

`Placement::On(child)` tries `ChildBatch`, then `ChildStandalone`, on that
Child Device; a Device that is not one of this Device's `children()` is
`InvalidArgument`. A `Placement` stays valid after the Child Device handle it
was built from is gone.

A `ChildBatch` Job is one handle to both Jobs. `status`, `wait`, `cancel`,
`id` and `queuePosition` reach the batch Job; the results, `payload`,
`payloadFormat` and `numShots` reach the member Job; `setPayload`,
`setNumShots` and `submit` are `BadState`. Its `id()` is the batch Job's:
re-attaching with `retrieveJob` yields the batch Job alone, whose results are
not readable.

`ChildBatch` is skipped once the Parent Device has refused the batch format.
That answer is remembered per Device for as long as the Driver stays loaded,
and `supports(Capability::BatchJobs)` shares it. A passing failure, such as a
network error, is not remembered.

To group several unsubmitted Jobs into one batch on a Parent Device yourself:

```cpp
// driver is a successfully loaded Driver; request is the JobRequest above.
auto devices = driver->devices();
if (devices.empty()) return;
const auto &parent = devices.front(); // choose the intended Parent Device
auto children = parent.children();
if (!children || children->empty()) return;
// The Device accepts the batch format; a given batch may still be refused.
if (!parent.supports(Capability::BatchJobs)) return;

std::vector<Job> jobs;
jobs.reserve(children->size());
for (const auto &child : *children) {
  auto job = child.createJob(request); // configure without submitting
  if (!job) return;
  jobs.push_back(std::move(*job));
}
auto batch = parent.createBatchJob(jobs);
if (!batch) return;
if (auto submitted = batch->submit(); !submitted) return;
// Wait for every constituent Job without a timeout, and skip rather than
// return on failure: returning early frees Jobs the batch may still hold.
for (auto &job : jobs) {
  auto status = job.wait(std::chrono::seconds(0)); // zero: no timeout
  if (!status || *status != JobStatus::Done) continue;
  auto counts = job.counts(); // results belong to each constituent Job
  if (!counts) continue;
  // Use *counts.
}
```

A batch Job's own results are `NotSupported`, and cancelling a constituent
Job is `NotSupported`. Keep the constituent Jobs alive until the batch Job
finishes. An empty batch, or an empty Payload, is passed to the Device, which
normally rejects it with `InvalidArgument`. `createBatchJob` on a Driver older
than Spec Version 1.3.1 is `InvalidArgument`, since that Spec Version has no
batch format; a 1.3.1+ Driver or Device that does not take the batch reports
its own error, such as `NotSupported`. Only `createBatchJob` builds a batch
Payload: `Job::setPayload` with `CIRCUIT_FORMAT_BATCHJOB` is
`InvalidArgument`.

The library does not check a manual batch's members: a member whose Payload
is not set, or whose Payload update failed after the batch was built, reaches
the Driver as you built it. A `ChildBatch` Job cannot be a member
(`InvalidArgument`): `submitJob` already submitted it.

### Compatibility with earlier releases

- **The default execution Device changed.** On a Device with Child Devices,
  `submitJob(request)` now runs on the first Child Device when it can
  (`ChildBatch` or `ChildStandalone`); it used to run, or fail, on the Device
  itself. `submitJob(request, Placement::Self())` restores the old behavior.
- **Source-compatible, not ABI-compatible.** Existing calls still compile,
  since the `Placement` argument has a default, but `Device::submitJob`'s
  type and mangled symbol changed: rebuild clients.
- **`supports(Capability::BatchJobs)` may be `false` on 1.3.1 and later**
  when the Device refuses the batch format, and may create and free one Job
  to find out.
- **A `ChildBatch` Job's ID** re-attaches to the batch Job only; its results
  are not readable after re-attachment.
- **`submit()` on a Job with no Payload** is now `BadState`, without a Driver
  call.

## The mqss-qdmi-driver QDMI Driver

`mqss-qdmi-driver` is a QDMI Driver built with this library. It exposes each
configured device library's Child Devices as client Devices. Load it like any
Driver, with `Client::loadDriver(path, …)`. The library never loads it
implicitly.

- **One binary per Spec Version:** `libmqss_qdmi_driver_v1_3_2.so` and
  `libmqss_qdmi_driver_v1_3_3.so`. Each loads only device libraries of its own
  Spec Version. A device library of the other version makes `loadDriver` fail
  with `NotSupported`.
- **Config:** `$QDMI_CONF` if set, otherwise
  `<sysconfdir>/mqss-qdmi-driver/qdmi.conf`. That default is the absolute
  path of the install prefix given at build time: it is baked into the
  binary. A relocated install does not find the config next to it, so set
  `$QDMI_CONF` there. A set but empty `$QDMI_CONF` is an error. The file has
  one device per line: `<library> <prefix> [KEY=value ...]`, with keys
  `TOKEN`, `BASEURL`, and `CUSTOM1`–`CUSTOM5`. The installed
  `qdmi.conf.example` documents the grammar.
- **Token:** a non-empty `SessionConfig::token` wins over a config `TOKEN`.
  The Driver forwards only `TOKEN` from the client session. `AUTHFILE`,
  `AUTHURL`, `USERNAME`, `PASSWORD`, and `PROJECTID` are `NotSupported`.
- **Not thread-safe.** Like this library, the Driver expects calls from one
  thread at a time.
- **Unknown Job handles:** a handle this Driver did not hand out, or one
  already freed, is `QDMI_ERROR_INVALIDARGUMENT` in every Job call, and
  `QDMI_job_free` ignores it. The Driver checks every handle against its
  live-Job registry, not only in batch lists.
- **A failed device finalize** leaves that device library loaded. This can
  happen in `QDMI_driver_shutdown`, or in the rollback of a failed
  `QDMI_driver_init`. The Driver then stays loaded, too, and refuses every
  later initialization in the same process with `FATAL`, even after it is
  unloaded and loaded again. A new process is needed. `loadDriver` reports
  such a rollback with the status of the failure that started it, and only
  the next load shows the `FATAL`.
- **Diagnostics:** a failed Driver initialization writes one line to stderr,
  naming the config file and line, and never a token. There is no other
  logging.

A device library used with this Driver must meet two requirements beyond
QDMI's own:

1. **Unique Job IDs across devices.** The Driver forwards each device's own
   Job IDs, but QDMI requires IDs that are unique for the whole Driver. With
   more than one device line in the config, the device libraries' Job IDs must
   therefore be unique across all of them, for example UUIDs. A device that
   numbers its Jobs `"1"`, `"2"`, … is still a conforming device library, but
   it cannot share a config with another device. Re-attaching to a Job always
   searches only the Device it is called on.
2. **The batch-handle contract.** A batch Job's `PROGRAM` holds the device Job
   handles of its members. The Driver frees a batch device Job before any of
   its members, and never uses a device Job handle after freeing it. It does
   not wait for a running batch to finish. So a device library must stop
   using the member handles in a batch device Job's `PROGRAM` once that batch
   device Job is freed, even if the batch keeps running.

A Job that has had a non-empty batch list accepted cannot be listed in
another batch until it is freed. A Job listed in an accepted batch cannot
become a batch Job until every batch listing it is freed.

## Session parameters

`SessionConfig` carries the QDMI session's authentication parameters:
`token`, `authFile`, `authUrl`, `username`, `password`, and `projectId`. Each
is set only when supplied, except `token`, which defaults to an empty string
and is always set, because some Drivers refuse `session_init` unless a token
has been set, even an empty one. They belong on `SessionConfig`, not `DeviceConfig`,
because they configure the one session a Driver's handle shares across
every Device opened on it, not the individual Device. None of these are
ever echoed back through any accessor, logged, or placed in an `Error`.

```cpp
auto device = client.openDevice(driverPath, "example_device",
                                 {.token = "my-token", .username = "alice"},
                                 {});
```

## Targeting different QDMI Spec Versions

QDMI changes incompatibly between Spec Versions (function signatures, enum
values, even which functions exist), and this library presents one interface
over all of them. As a client you generally don't need to know which of the 7
supported Spec Versions a Driver implements, but three things follow from how
that is handled:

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

   | `Capability`                           | Present since | Absent-version behavior      |
   | -------------------------------------- | ------------- | ---------------------------- |
   | `Reattachment` (`Device::retrieveJob`) | 1.3.3         | `ErrorCode::NotSupported`    |
   | `BatchJobs` (`Device::createBatchJob`) | 1.3.1         | `ErrorCode::InvalidArgument` |
   | `QueuePosition` (`Job::queuePosition`) | 1.3.3         | `ErrorCode::NotSupported`    |
   | `QueueLength` (`Device::queueLength`)  | 1.3.3         | `ErrorCode::NotSupported`    |

   Calling a version-gated accessor on a Device whose Spec Version doesn't
   support it always returns the error listed above rather than crashing,
   returning garbage, or silently no-op'ing. `createBatchJob` is the one
   `InvalidArgument`: before 1.3.1 QDMI defines no batch Payload format, so
   the request itself is invalid.

   From 1.3.1, `supports(Capability::BatchJobs)` also asks the Device: it
   creates one Job, sets the batch format and frees the Job, never
   submitting it. `true` means the Device accepts the batch format; a given
   batch may still be refused.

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
message. `Error` carries no raw QDMI status code and no Driver identity:
every handle belongs to exactly one Driver, so the handle that failed already
identifies it.

```cpp
if (!result) {
  switch (result.error().code()) {
    case ErrorCode::NotSupported: /* feature not offered, or a Driver value QDMI does not define */ break;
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

It also runs `Device::submitJob` with the default placement once per Device,
on the same Payload, whatever the literal `Job::submit()` row showed. The
`Device::submitJob(Auto)` row names the workflow that ran; its Job is waited
on with `--timeout-s` and canceled if it does not finish. A `Job::submit()`
row skipped as `blocked by the library: Payload not set` means the Device
refused the Payload, so the library did not submit it.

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
    [device-path] [device-prefix] [token] [base-url] [payload-type]
```

All five arguments are optional and default to the CMake-configured example
Device fixture (`device-path`, `device-prefix`), `"device-check"` (`token`),
empty (`base-url`), and `"qasm2"` (`payload-type`). Use `"qir"` to submit the
embedded QIR Payload instead; other Payload types are rejected.
`device-prefix` is the symbol prefix the
Device's `QDMI_device_*` functions are exported under (e.g. `CXX` for
`CXX_QDMI_device_initialize`), set by that Device's own build, not something
you can guess from its path.

Build the library with `-DMQSS_SUBMITTER_BUILD_TOOLS=OFF` to skip this tool
too.

## Building and running the test suite

See the top-level [`README.md`](../README.md) for build, test and check
instructions.
