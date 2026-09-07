# The QDMI version contract

MQSSSubmitter speaks QDMI through a per-version shim: one compiled instantiation of the vendored
wrapper per supported QDMI release, selected at runtime by `mqss::submitter::createSubmitter()`.
This page is the authoritative reference for that contract — what is supported, what a caller must
declare, and what happens when a declaration is wrong.

_QDMI 1.1.x and earlier are not supported; the floor is 1.2.0._

## The seven supported versions

| Version | `BatchJob` format | Child devices | Queue length | `retrieveJobById` | Example driver target       |
| ------- | :---------------: | :-----------: | :----------: | :---------------: | --------------------------- |
| 1.2.0   |        no         |      no       |      no      |        no         | `qdmi_example_driver_1_2_0` |
| 1.2.1   |        no         |      no       |      no      |        no         | `qdmi_example_driver_1_2_1` |
| 1.2.2   |        no         |      no       |      no      |        no         | `qdmi_example_driver_1_2_2` |
| 1.3.0   |        no         |      no       |      no      |        no         | `qdmi_example_driver_1_3_0` |
| 1.3.1   |        yes        |      yes      |      no      |        no         | `qdmi_example_driver_1_3_1` |
| 1.3.2   |        yes        |      yes      |      no      |        no         | `qdmi_example_driver_1_3_2` |
| 1.3.3   |        yes        |      yes      |     yes      |        yes        | `qdmi_example_driver_1_3_3` |

The registry (`VersionRegistry.h`) keys every capability off the exact patch release rather than off
a minor number, which is why 1.3.0's row matches 1.2.x rather than 1.3.1's.

This set is fixed: a build either speaks all seven or is broken. There is no build option to trim
it, and no eighth row for a version this build has not compiled a shim for.

## Why the declaration is required and authoritative

The declared QDMI version is a **declaration the caller makes**, not something this library
discovers. Two facts make a probe-only design impossible:

- **1.2.0 through 1.3.2 export an identical client function set.** Every one of the nineteen entry
  points the wrapper resolves has the same signature in all seven supported versions, and the only
  two things that vary — `QDMI_PROGRAM_FORMAT_MAX`'s value and whether
  `QDMI_session_retrieve_job_by_id` exists — cannot tell five of the seven versions apart from each
  other by symbol presence alone.
- **No probe can recover a patch level from any supported driver.** The probe can find a symbol
  whose presence or absence _contradicts_ a declaration, but it can never _confirm_ one: finding
  `QDMI_session_retrieve_job_by_id` narrows a driver to 1.3.3, and finding it absent narrows a driver
  to "1.2.0 through 1.3.2, indistinguishable" — never to one exact release.

So the contract is **"config declares, probe refutes."** `createSubmitter()` resolves the declared
version against the registry, then asks the probe only whether the driver's own symbols contradict
that declaration — never whether they confirm it. A caller that declares the wrong minor for its
actual driver is caught this way (`Error::Kind::AbiMismatch`, naming both the declared version and
the band the probe found); a caller that declares the wrong patch within a probe-indistinguishable
band is not caught, because nothing observable differs. Set the declared version to what the driver
was actually built against — there is no fallback that recovers from getting this wrong.

## Why an unknown version is rejected rather than approximated

A declaration outside the seven supported versions is refused with
`Error::Kind::AbiMismatch` naming the supported set, never approximated to the nearest known release.
This build has compiled no shim for an unlisted version, so there is no vtable to dispatch through
even if the approximation happened to be correct. That the client ABI is stable across the whole
_supported_ range (every entry point identical in signature, only enum values and one symbol's
presence varying) is a fact about that range — it is not a promise that holds for versions outside
it, and treating it as one would mean driving an ABI this build has never seen.

## The `AbiVersion` break

`AbiVersion` (`include/mqss/submitter/ISubmitter.h`) carries `major`, `minor`, and `patch`.
`operator==` compares all three fields — "is this the same release?" — because the registry is keyed
per patch release, not per minor. `isCompatibleWith()` answers a different question, "can these two
speak to each other?", and applies QDMI's own compatibility rule: ignore the patch, require the same
major and minor. The two questions are kept separate because they have different answers for the
same pair of versions: 1.3.1 and 1.3.2 are `isCompatibleWith()` but not `operator==`.

## The installed package needs no QDMI

`find_package(MQSSSubmitter CONFIG)` pulls in no QDMI dependency of any kind, and
`ISubmitter.h` — one of the two headers the package installs — names no QDMI type, enum, or handle.
QDMI is entirely a build-time concern of this repository: the seven per-version shims are compiled
here, and what a consumer links against is `mqss::mqss_submitter`, a plain shared library with a
QDMI-free public interface. `tests/package/` proves this by configuring and building a consumer
against the installed package in an environment with no QDMI package, headers, or checkout reachable
at all.
