# MQSS Submitter

A C++23 library presenting one stable interface (`Client`, `Driver`,
`Device`, `Job`, `Error`) to high-level clients over QDMI, a low-level C
driver interface that changes incompatibly between Spec Versions (7
supported: `1.2.0`, `1.2.1`, `1.2.2`, `1.3.0`, `1.3.1`, `1.3.2`, `1.3.3`).
See [`docs/architecture.md`](docs/architecture.md)
for how that's done.

## Using this library

See [`docs/usage.md`](docs/usage.md) for a walkthrough: linking the
library, submitting a Job end-to-end, working with Child Devices, and
targeting different QDMI Spec Versions from client code.

- `cmake --build build --target mqss-submitter-probe` builds
  `mqss-submitter-probe`, a hand-run diagnostic that reports what any QDMI
  Driver supports. See [`docs/usage.md`](docs/usage.md#probing-a-driver-from-the-command-line).
- [`drivers/mqss-qdmi-driver/`](drivers/mqss-qdmi-driver/) is a QDMI Driver
  that exposes the Child Devices of its configured device libraries as
  Devices. See [`docs/usage.md`](docs/usage.md#the-mqss-qdmi-driver-qdmi-driver).

## Developing this library

See [`docs/adding-a-qdmi-version.md`](docs/adding-a-qdmi-version.md) for the
checklist to wire in a new QDMI Spec Version.

## Building

Use the dev container for builds and tests. Native macOS builds against
Homebrew's protobuf currently hit an abseil/protobuf ABI mismatch. The
[`Dockerfile`](.devcontainer/Dockerfile) supplies GCC/G++, CMake, Ninja,
clang-format, clang-tidy, protobuf, GoogleTest, and pre-commit:

```sh
docker build -t mqss-submitter-dev -f .devcontainer/Dockerfile .devcontainer
docker run --rm -it -v "$(pwd)":/workspace -w /workspace mqss-submitter-dev
```

Inside the container:

```sh
cmake -S . -B build -G Ninja
cmake --build build
```

The first configure needs network access. CMake fetches the QDMI headers,
the MQSS Integration & Deployment Framework, and test dependencies. Later
builds reuse the sources under `build/_deps`.

The default top-level build includes tests, diagnostic tools, and both
`mqss-qdmi-driver` binaries. For a library-only build, configure with:

```sh
cmake -S . -B build-library -G Ninja \
  -DMQSS_SUBMITTER_BUILD_TESTS=OFF \
  -DMQSS_SUBMITTER_BUILD_TOOLS=OFF \
  -DMQSS_SUBMITTER_BUILD_DRIVER=OFF
cmake --build build-library
```

See [build-time options](docs/usage.md#build-time-options) and
[installation](docs/usage.md#installing-mqss-submitter) for consumption and
packaging details. Host builds need a C++23 compiler, CMake >= 3.31, and
Protobuf development packages; the container supplies these.

## Testing

Tests use [GoogleTest](https://github.com/google/googletest). Run them with:

```sh
ctest --test-dir build --output-on-failure
```

Filter tests with `ctest --test-dir build -R 'Suite.Case' --output-on-failure`.
Driver tests are prefixed with `v1_3_2.` or `v1_3_3.`.

## Checks

`cmake --build build --target check` builds, runs the test suite, and checks
`clang-tidy` compliance in one step. This is what CI's build job runs.
Use a build with `MQSS_SUBMITTER_BUILD_TESTS=ON` for this target.

[pre-commit](https://pre-commit.com) hooks (SPDX license headers, formatting,
spelling, etc.) are configured in
[`.pre-commit-config.yaml`](.pre-commit-config.yaml):

```sh
pre-commit run --all-files
```
