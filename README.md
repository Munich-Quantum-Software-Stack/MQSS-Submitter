# MQSS Submitter

A C++23 library presenting one stable interface to high-level clients, over a
low-level C driver interface (QDMI) that changes incompatibly between spec
versions.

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
