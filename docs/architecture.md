# Architecture

This is a visual companion to the code: a picture of how the public API,
the internal Adapter framework, and the vendored QDMI headers fit together.

Diagrams are [Mermaid](https://mermaid.js.org), embedded directly as fenced
code blocks — the block you see below **is** the diagram's editable source,
rendered automatically by GitHub, GitLab and the VS Code/JetBrains Markdown
previewers. Edit the block in place; there is no separate build step or
generated-image file to keep in sync.

## Public/internal split

`include/mqss/submitter/` is the only installed, public surface, and never
transitively includes a QDMI header. Every QDMI type and per-version Adapter
lives under `src/internal/`, split further so that **each translation unit
includes headers from at most one QDMI Spec Version** — this is what
lets incompatible Spec Versions coexist in the same process without their
macros and enums colliding. The 1.2.1/1.2.2 members of the byte-identical
1.2.0/1.2.1/1.2.2/1.3.0 family are omitted below for space; they follow the
same shape as 1.2.0.

```mermaid
graph TD
    subgraph Public["include/mqss/submitter/ — installed, never includes a QDMI header"]
        Client
        Driver
        Device
        Job
        Site
        Operation
        Capability
        ScaledValue
        Version
        ErrorT["Error"]
    end

    subgraph Internal["src/internal/ — never installed"]
        DriverImpl
        Bootstrap
        Adapter["Adapter&lt;SpecVersion&gt; template"]
        AdapterTraits["AdapterTraits&lt;SpecVersion&gt;"]
        AdapterRegistry
        AdapterDescriptor
        SupportedAdapters["SupportedAdapterRegistry"]
    end

    subgraph AdapterTUs["src/internal/adapters/ — one TU per Spec Version"]
        A120["AdapterDescriptor_1_2_0.cpp"]
        A130["AdapterDescriptor_1_3_0.cpp"]
        A131["AdapterDescriptor_1_3_1.cpp"]
        A132["AdapterDescriptor_1_3_2.cpp"]
        A133["AdapterDescriptor_1_3_3.cpp"]
    end

    subgraph Vendored["Vendored QDMI headers, one per Spec Version (cmake/FetchQDMI.cmake)"]
        Q120["qdmi::v1.2.0"]
        Q130["qdmi::v1.3.0"]
        Q131["qdmi::v1.3.1"]
        Q132["qdmi::v1.3.2"]
        Q133["qdmi::v1.3.3"]
    end

    Client --> Driver
    Driver --> DriverImpl
    Device --> DriverImpl
    Job --> DriverImpl
    DriverImpl --> Bootstrap
    DriverImpl --> SupportedAdapters
    SupportedAdapters --> A120
    SupportedAdapters --> A130
    SupportedAdapters --> A131
    SupportedAdapters --> A132
    SupportedAdapters --> A133
    A120 --> Adapter
    A130 --> Adapter
    A131 --> Adapter
    A132 --> Adapter
    A133 --> Adapter
    Adapter --> AdapterTraits
    AdapterTraits --> AdapterDescriptor
    A120 -.includes.-> Q120
    A130 -.includes.-> Q130
    A131 -.includes.-> Q131
    A132 -.includes.-> Q132
    A133 -.includes.-> Q133
```

## Public handle ownership

Every handle derived from a `Driver` — `Device`, `Job`, `Site`,
`Operation` — shares ownership of the same `internal::DriverImpl` control
block via `shared_ptr`. `DriverImpl` unloads the Driver (`session_free`, then
`driver_shutdown` if present, then `dlclose`) only once the last such handle
is destroyed, regardless of whether the caller's own `Driver` object is still
alive.

```mermaid
classDiagram
    class Client {
        +loadDriver(path, sessionConfig) Driver
        +openDevice(path, deviceName, sessionConfig, deviceConfig) Device
    }
    class Driver {
        +devices() vector~Device~
    }
    class Device {
        +name() string
        +deviceId() string
        +sites() vector~Site~
        +operations() vector~Operation~
        +supports(Capability) bool
        +createJob() Job
        +createJob(JobRequest) Job
        +submitJob(JobRequest, Placement) Job
        +retrieveJob(jobId) Job
        +createBatchJob(jobs) Job
    }
    class Job {
        +setPayload(format, payload)
        +setNumShots(numShots)
        +submit()
        +workflow() Workflow
        +status() JobStatus
        +wait(timeout) JobStatus
        +counts() Counts
        +shots() vector~string~
    }
    class Site {
        +index() uint64
        +t1() ScaledValue
    }
    class Operation {
        +name(siteSet) string
        +duration(siteSet) ScaledValue
    }
    class Error {
        +code() ErrorCode
        +message() string
    }
    class DriverImpl {
        <<internal control block, shared_ptr-owned>>
        +version() SpecVersion
        +descriptor() AdapterDescriptor
    }

    Client ..> Driver : creates
    Client ..> Device : creates
    Driver --> DriverImpl : shares ownership
    Device --> DriverImpl : shares ownership
    Job --> DriverImpl : shares ownership
    Site --> DriverImpl : shares ownership
    Operation --> DriverImpl : shares ownership
    Device --> Job : creates
    Device --> Site : reports
    Device --> Operation : reports
```

## Driver load: version bootstrap and Adapter dispatch

`establishSpecVersion` walks the **frozen bootstrap subset** — five QDMI
functions assumed signature-stable across every supported Spec Version — to
identify the exact `major.minor.patch` before anything else touches the
Driver. That version is then matched **exactly** against
`SupportedAdapterRegistry`; an unregistered version is refused, never
approximated with the nearest older Adapter.

```mermaid
sequenceDiagram
    participant App as Caller
    participant C as Client
    participant DI as DriverImpl
    participant BS as Bootstrap
    participant Reg as SupportedAdapterRegistry
    participant Lib as Driver library (dlopen)

    App->>C: loadDriver(path, sessionConfig)
    C->>DI: DriverImpl::load(path, ...)
    DI->>Lib: dlopen(path)
    DI->>BS: establishSpecVersion(resolve, ...)
    BS->>Lib: session_alloc
    BS->>Lib: session_set_parameter(TOKEN, "")
    BS->>Lib: session_init
    BS->>Lib: query_session_property(DEVICES)
    BS->>Lib: query_device_property(LIBRARYVERSION)
    BS-->>DI: BootstrapResult{version, session, ...}
    DI->>Reg: resolve(version)
    alt version registered
        Reg-->>DI: AdapterDescriptor
        DI-->>C: shared_ptr<DriverImpl>
        C-->>App: Driver
    else version unmatched
        Reg-->>DI: Error(NotSupported)
        DI-->>C: Error
        C-->>App: Error
    end
```

## How QDMI enumerator values are mapped and verified

QDMI's own headers are never included outside `src/internal/`, and most of
that code doesn't include any vendored header at all: everywhere except the
per-version Adapter TUs, QDMI enumerator values (property/parameter IDs,
status codes, ...) are hand-transcribed as local `constexpr int`s — because
this code is shared across every Spec Version and cannot pick one version's
header as "canonical" without breaking the coexistence guarantee above.
Two build-time mechanisms keep those numbers honest instead of trusting the
transcription silently:

- **Enumerators that vary by version** (e.g.
  `QDMI_PROGRAM_FORMAT_BATCHJOB`, only present from 1.3.1) become
  `AdapterDescriptor` fields, resolved once per version inside that
  version's own `AdapterDescriptor_X_Y_Z.cpp` — the one place allowed to
  include that version's real header — each `static_assert`ed there before
  use.
- **Enumerators assumed identical across every supported version** (the
  large majority — Job/Device/Operation/Site property and parameter IDs,
  QDMI status codes, the `CUSTOM1..5` custom-slot numbering) are instead
  verified by [`tests/qdmi/MirroredConstantsSignatureCheck.cpp`](../tests/qdmi/MirroredConstantsSignatureCheck.cpp):
  a `static_assert`-only file, compiled once per vendored header (mirroring
  `BootstrapSubsetSignatureCheck.cpp`'s pattern for the bootstrap subset's
  function _signatures_), so a future Spec Version reordering one of these
  values fails `cmake --build build --target check` instead of a live call
  silently doing the wrong thing.

Adding a mirrored constant to shared code without a matching `static_assert`
in that file is the one gap this doesn't catch automatically — see
[`docs/adding-a-qdmi-version.md`](adding-a-qdmi-version.md) for the manual
step this requires.

## Child Devices: load-time discovery and mqss-qdmi-driver

For Spec Version 1.3.1 and later, `DriverImpl` discovers Child Devices once,
right after the version bootstrap and the `DEVICES` query. First it reads
each Device's `CHILDDEVICES` with a checked list read. Then it checks each
list on its own, then all lists against each other, and only then commits.
The result is independent of the order of the lists. Records hold indices,
never public handles, so `children()` builds `Device` handles on demand and
no ownership cycle forms.

```mermaid
flowchart LR
    B["bootstrap +\nDEVICES"] --> C["collect: CHILDDEVICES\nper Device (checked read)"]
    C --> S["check each list:\nin DEVICES, well formed"]
    S --> X["check lists together:\none parent, one level"]
    X --> R["commit: accepted lists →\nparent/children indices"]
    R --> D["Driver::devices(): top-level\nDevice::children(): accepted list\nor NotSupported"]
```

`drivers/mqss-qdmi-driver/` is a separate QDMI Driver: one `MODULE` per
Spec Version, built from one source tree. It shares no code with the
library. It gives each configured device library a device session for the
Parent Device and one for each Child Device. It reports all of them in
`DEVICES`, as the [Child Device rule](usage.md#child-devices) requires. It
translates client Jobs to device Jobs, including batch lists, which it checks
against a per-session registry and pins until every batch device Job holding
a member is freed.

```mermaid
flowchart LR
    App["mqss::submitter\n(Client/Driver/Device/Job)"] -->|"QDMI client\ninterface"| Drv["mqss-qdmi-driver\nv1.3.x"]
    Drv -->|"device session\n(parent)"| Lib["device library\n(&lt;prefix&gt;_QDMI_device_*)"]
    Drv -->|"device session per child\n(CHILDDEVICE set)"| Lib
```

## Job placement

`Device::submitJob(request, placement)` forwards to `internal::JobPlacement`
([`src/internal/JobPlacement.h`](../src/internal/JobPlacement.h)), a friend of
`Device`, `Job` and `Placement`. It builds an ordered list of attempts from
the placement and the Device's accepted child list, and runs them until one
submits:

```mermaid
flowchart LR
    S["submitJob(request,\nplacement)"] --> P{"placement,\nchild list"}
    P -->|"Self, or no usable\nChild Devices"| SA["Standalone\non the Device"]
    P -->|"Auto / On(child)"| C{"cached batch\nrefusal?"}
    C -->|"no"| CB["ChildBatch: batch Job on the\nparent + member Job on the child"]
    C -->|"yes: skip"| CS["ChildStandalone\non the child"]
    CB -->|"failed before submit,\nor definitive refusal"| CS
    CS -->|"same; Auto only"| SP["Standalone\non the parent"]
    CB -->|"uncertain submit"| E["stop: combined Error"]
    CS -->|"uncertain submit"| E
```

A definitive refusal is `NotSupported`, `InvalidArgument` or
`NotImplemented`; any other submit error means the Device may have accepted
the Job, so the chain stops rather than submit the Payload twice.

A `ChildBatch` result is one `Job` handle owning both QDMI Jobs: the member
in `rawJob_`, the batch in `batchRawJob_`. Control calls go to the batch Job,
result and Payload calls to the member Job, and the batch Job is always freed
first. Everything that allocates is built before the batch Job is submitted.

Whether a Device accepts the batch format is cached on its
`DriverDeviceRecord` (`batchJobs`) for as long as the `DriverImpl` lives, so
every handle of that Device shares it. Both `supports(Capability::BatchJobs)`
and the `ChildBatch` attempt write it; only a definitive answer
(`NotSupported`/`InvalidArgument` or acceptance) is stored.

## Where to look next

- [`docs/usage.md`](usage.md) — how to use the library as a client, including
  targeting different Spec Versions.
- [`docs/adding-a-qdmi-version.md`](adding-a-qdmi-version.md) — how to extend
  this architecture with a new Spec Version's Adapter.
