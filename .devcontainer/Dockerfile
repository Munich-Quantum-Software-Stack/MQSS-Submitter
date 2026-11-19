FROM ubuntu:26.04

ENV DEBIAN_FRONTEND=noninteractive

ARG USERNAME=ubuntu
ARG USER_UID=1000
ARG USER_GID=$USER_UID

RUN if ! id -u $USERNAME >/dev/null 2>&1; then \
    groupadd --gid $USER_GID $USERNAME && \
    useradd --uid $USER_UID --gid $USER_GID -m $USERNAME; \
    fi \
    && apt-get update && apt-get install -y sudo \
    && echo $USERNAME ALL=\(root\) NOPASSWD:ALL > /etc/sudoers.d/$USERNAME \
    && chmod 0440 /etc/sudoers.d/$USERNAME \
    && rm -rf /var/lib/apt/lists/*

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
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

USER $USERNAME
WORKDIR /workspaces
