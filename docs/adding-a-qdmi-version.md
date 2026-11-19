# Adding a new QDMI Spec Version

This is the checklist for wiring in a new QDMI Spec Version release (e.g.
QDMI ships `1.3.4` or `1.4.0`). [`docs/architecture.md`](architecture.md)
has the diagrams this page's steps produce.

## Before you touch any file

Decide, by diffing the new version's vendored QDMI headers against the
nearest existing supported version's:

- **Does it join an existing byte-identical header family** (like
  1.2.0/1.2.1/1.2.2/1.3.0), or is it its own thing? This decides
  whether you write a new `.cpp` that reuses a shared traits base (see
  [`AdapterDescriptor12Family.h`](../src/internal/adapters/AdapterDescriptor12Family.h))
  or a fully standalone one.
- **Did any of the frozen bootstrap subset's 5 function signatures change**
  (`session_alloc`, `session_set_parameter`, `session_init`,
  `session_query_session_property`, `device_query_device_property`)? If so,
  this is not a mechanical addition — the bootstrap subset's entire premise
  is that these 5 signatures are stable across every supported version, so a
  real change here means reworking how a Driver's Spec Version is
  established, not just adding registry entries.
  The build will tell you: see step 8.
- **Which enumerator values changed**, or which new version-gated features
  (batch jobs, re-attachment, queue length/position, child devices, ...)
  appeared. This is the actual content of the `AdapterDescriptor` you're
  about to write. If the diff instead touches an enumerator already covered
  by [`tests/qdmi/MirroredConstantsSignatureCheck.cpp`](../tests/qdmi/MirroredConstantsSignatureCheck.cpp)
  (a value this library assumes is identical across every version, mirrored
  in shared, non-version-templated code) rather than a new or version-gated
  one, add the new value's `static_assert` there too — this is the one part
  of that mechanism that stays manual, the same limitation the
  bootstrap-subset check already accepts for its 5 functions.

## The checklist

```mermaid
graph TD
    A["1. Register the version"] --> B["2. Diff headers: new family or standalone?"]
    B --> C["3. Write the Adapter TU"]
    C --> D["4. Declare + register the factory"]
    D --> E["5. Check the CMake object library"]
    E --> F["6. Add golden file + per-version test"]
    F --> G["7. Extend cross-version tests"]
    G --> H["8. cmake --build build --target check"]
    H --> I{Bootstrap signature\ncheck still passes?}
    I -->|no| J["Stop: bootstrap subset\nbroke, not a mechanical fix"]
    I -->|yes| K["9. Update this page's own docs"]
```

1. **Register the version in two places:**
   - [`cmake/FetchQDMI.cmake`](../cmake/FetchQDMI.cmake)'s
     `MQSS_SUBMITTER_QDMI_VERSIONS` list — this both fetches the header set
     as `qdmi::v<version>` and (via the shared loops in
     [`tests/CMakeLists.txt`](../tests/CMakeLists.txt)) automatically gets a
     `qdmi_bootstrap_subset_signature_check_<version>` target, a
     `mirrored_constants_signature_check_<version>` target, and (via
     [`cmake/FetchQDMIExampleDriverFixture.cmake`](../cmake/FetchQDMIExampleDriverFixture.cmake))
     a built example-driver/device fixture pair, with no further CMake
     changes needed for any of them.
   - [`include/mqss/submitter/Version.h`](../include/mqss/submitter/Version.h)'s
     `SupportedSpecVersions` array, and bump its `std::array<SpecVersion, N>`
     size.

2. **Diff the new version's headers** against the nearest existing one (see
   "Before you touch any file" above) to decide family membership.

3. **Write the Adapter translation unit** — the _only_ TU that includes this
   version's vendored QDMI header:
   - New standalone version: `src/internal/adapters/AdapterDescriptor_X_Y_Z.cpp`,
     modeled on [`AdapterDescriptor_1_3_1.cpp`](../src/internal/adapters/AdapterDescriptor_1_3_1.cpp)
     or [`AdapterDescriptor_1_3_3.cpp`](../src/internal/adapters/AdapterDescriptor_1_3_3.cpp).
   - Joining an existing family: add a 5th `.cpp` alongside the
     1.2.0/1.2.1/1.2.2/1.3.0 ones, including the shared
     `AdapterDescriptor12Family.h` body plus this version's own header.
   - Either way: `static_assert` every enumerator value and `_MAX`
     sentinel you rely on **before** using it — a real header change then
     fails the build, not a live call. Specialize
     `AdapterTraits<SpecVersion{X, Y, Z}>::describe()` to
     build the `AdapterDescriptor` (add new fields to
     [`AdapterDescriptor.h`](../src/internal/AdapterDescriptor.h) first if
     this version introduces a new axis of variation — don't
     overload an existing field's meaning). End the file with a
     `describeAdapter_X_Y_Z()` free function calling
     `Adapter<SpecVersion{X, Y, Z}>::describe()`.

4. **Declare and register the factory:**
   - Add `describeAdapter_X_Y_Z()`'s declaration to
     [`AdapterFactories.h`](../src/internal/adapters/AdapterFactories.h).
   - Add its entry to
     [`SupportedAdapters.cpp`](../src/internal/SupportedAdapters.cpp)'s
     `SupportedAdapterRegistry` array, and bump the registry's declared size
     (`AdapterRegistry<AdapterDescriptor, N>`) in
     [`SupportedAdapters.h`](../src/internal/SupportedAdapters.h) to match.

5. **Check the CMake object library** — there is nothing to edit:
   [`src/CMakeLists.txt`](../src/CMakeLists.txt) loops over step 1's
   `MQSS_SUBMITTER_QDMI_VERSIONS`, giving every version (family members
   included) its own `mqss_adapter_descriptor_X_Y_Z` `OBJECT` library that
   compiles step 3's `AdapterDescriptor_X_Y_Z.cpp` against **exactly**
   `qdmi::vX.Y.Z` and nothing else (never combine two versions' headers in
   one TU, since their macros/enums would collide), and embeds its objects
   into `mqss_submitter` via `$<TARGET_OBJECTS:...>`. Configure fails if
   that file is missing or named differently.

6. **Add the golden file and per-version test:**
   - `tests/golden/adapter_descriptor_X_Y_Z.txt`, generated from
     `toGoldenString(describeAdapter_X_Y_Z())` (see
     [`AdapterDescriptorGolden.h`](../src/internal/AdapterDescriptorGolden.h)) —
     check in what the Adapter actually produces, don't hand-write it.
   - A new `TEST(AdapterDescriptorGolden, ...)` case in
     [`AdapterDescriptorGoldenTest.cpp`](../tests/AdapterDescriptorGoldenTest.cpp)
     comparing against it.
   - A dedicated `AdapterDescriptor_X_Y_Z_Test.cpp` (see the 1.3.1/1.3.2/1.3.3
     ones for the shape) exercising whatever is new about this
     version's behavior, and add it to
     [`tests/CMakeLists.txt`](../tests/CMakeLists.txt)'s test source list.

7. **Extend cross-version coverage:** add the new version's fixture to
   [`AllVersionsFixtureSmokeTest.cpp`](../tests/AllVersionsFixtureSmokeTest.cpp)'s
   parametrization.

8. **Run `cmake --build build --target check`.** This alone exercises:
   - Every `static_assert` from step 3, across a real build of this
     version's header.
   - `qdmi_bootstrap_subset_signature_check_<version>`, compiling
     [`tests/qdmi/BootstrapSubsetSignatureCheck.cpp`](../tests/qdmi/BootstrapSubsetSignatureCheck.cpp)
     against this version's real header — a real signature break here
     means **stop**: this is the bootstrap-subset exception case from
     "before you touch any file," not something to patch around locally.
   - `mirrored_constants_signature_check_<version>`, compiling
     [`tests/qdmi/MirroredConstantsSignatureCheck.cpp`](../tests/qdmi/MirroredConstantsSignatureCheck.cpp)
     against this version's real header — runs automatically alongside the
     bootstrap one, with no CMake changes needed since both share the same
     `MQSS_SUBMITTER_QDMI_VERSIONS` loop from step 1.
   - The full test suite, including the new golden file and per-version
     test.
   - `clang-tidy` across the new TU.

9. **Update this page's own examples** if the checklist itself changed
   shape, and note the new version's family membership wherever this
   library's other docs describe the supported-version list.

## Things to keep in mind throughout

- **Never fall back to the nearest older Adapter.** An unregistered or
  unmatched version is refused with a named `Error` — resist the
  temptation to reuse an existing `AdapterTraits` specialization "because
  it's probably compatible."
- **One Adapter TU per Spec Version's header, always.** This is what makes
  runtime coexistence of incompatible versions possible — two versions'
  macros/enums can never collide in the same translation unit.
- **Exact match, patch included.** `1.3.1` and `1.3.2` are matched as
  distinct versions even where their client-facing surface is identical.
  Both declare `QDMI_DEVICE_PROPERTY_CHILDDEVICES` (recorded as
  `hasChildDevices` in
  [`AdapterDescriptor.h`](../src/internal/AdapterDescriptor.h)), but 1.3.2
  changed what a device library returns for it. That difference is not a
  descriptor field: whatever a Driver returns is checked against the Child
  Device rule when the Driver loads.
- **A new `Capability`** (as opposed to a new value for an existing one)
  needs a new enumerator in
  [`Capability.h`](../include/mqss/submitter/Capability.h) and a
  corresponding `AdapterDescriptor` field, wired into whichever public
  accessor(s) it gates.
- **Naming stays consistent with the rest of this library.** Whatever the
  new version's own QDMI header calls things, use this library's existing
  terms instead — e.g. `Site` rather than "qubit," `Operation` rather than
  "gate," `Driver` rather than "backend" or "plugin" — even where that's
  QDMI's own upstream wording.
- **`mqss-qdmi-driver` is separate.** The Driver in
  `drivers/mqss-qdmi-driver/` builds one binary per Spec Version, listed in
  that directory's `MQSS_QDMI_DRIVER_VERSIONS`, and a binary loads only
  device libraries of its own version. A new Spec Version needs no library
  change for the Driver. Supporting it in the Driver means a new
  `mqss_qdmi_driver_v<version>` build: add the version to that list, gate any
  new or changed entry point as `QDMI_session_retrieve_job_by_id` is gated,
  and extend `tests/driver/` and the multicore test device library.
