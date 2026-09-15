# MQSS Submitter

A C++23 library presenting one stable interface (`Client`, `Driver`,
`Device`, `Job`, `Result`) to high-level clients, over QDMI — a low-level C
driver interface that changes incompatibly between Spec Versions (7
supported, `1.2.0`–`1.3.3`). See [`docs/architecture.md`](docs/architecture.md)
for how that's done.

## Using this library

See [`docs/usage.md`](docs/usage.md) for a walkthrough — linking the
library, submitting a Job end-to-end, and targeting different QDMI Spec
Versions from client code.

- `cmake --build build --target mqss-submitter-probe` builds
  `mqss-submitter-probe`, a hand-run diagnostic that reports what any QDMI
  Driver supports. See [`docs/usage.md`](docs/usage.md#probing-a-driver-from-the-command-line).

## Developing this library

See [`docs/adding-a-qdmi-version.md`](docs/adding-a-qdmi-version.md) for the
checklist to wire in a new QDMI Spec Version.

## Building

A dev container with the full toolchain (GCC/G++, CMake, Ninja, clang-format,
clang-tidy, protobuf, GoogleTest, pre-commit) is provided via the
[`Dockerfile`](.devcontainer/Dockerfile):

```sh
docker build -t mqss-submitter-dev .
docker run --rm -it -v "$(pwd)":/workspace -w /workspace mqss-submitter-dev
```

Inside the container (or on a host with the same toolchain installed):

```sh
cmake -S . -B build -G Ninja
cmake --build build
```

The first configure fetches the QDMI headers for all 7 supported Spec
Versions, plus the real v1.3.3 example driver/device (used as test
fixtures), directly from GitHub via `FetchContent` — nothing is vendored
into this repo, so expect the first configure to take a while and require
network access. A fresh clone needs no separate vendoring step beyond that
first `cmake -S . -B build`.

## Testing

Tests use [GoogleTest](https://github.com/google/googletest). Run them with:

```sh
ctest --test-dir build --output-on-failure
```

## Checks

`cmake --build build --target check` builds, runs the test suite, and checks
`clang-tidy` compliance in one step — this is what CI's build job runs.

[pre-commit](https://pre-commit.com) hooks (SPDX license headers, formatting,
spelling, etc.) are configured in
[`.pre-commit-config.yaml`](.pre-commit-config.yaml):

```sh
pre-commit run --all-files
```
