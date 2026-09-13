FROM ubuntu:26.10

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    gcc \
    g++ \
    cmake \
    ninja-build \
    git \
    clang-format \
    clang-tidy \
    libgtest-dev \
    libgmock-dev \
    protobuf-compiler \
    libprotobuf-dev \
    pre-commit \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace
