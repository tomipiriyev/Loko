#Source: https://gitlab.com/hfsstudio/ci-images

FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive

ENV CLANG_VERSION=22
ENV GCC_ARM_VERSION=15.3.rel1
ENV GCC_ARM_PACKAGE=arm-gnu-toolchain-${GCC_ARM_VERSION}-x86_64-arm-none-eabi
ENV GCC_DOWNLOAD_REPO=https://gitlab.arm.com/api/v4/projects/tooling%2Fgnu-toolchains-for-arm/packages/generic/gnu-toolchain

ENV PIPX_HOME=/opt/pipx
ENV PIPX_BIN_DIR=/usr/local/bin

COPY ./.devcontainer/bashrc.template /root/.bashrc

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
    autoconf \
    automake \
    bc \
    bear \
    build-essential \
    bzr \
    ca-certificates \
    ccache \
    cloc \
    cmake \
    cppcheck \
    curl \
    device-tree-compiler \
    doxygen \
    dwarves \
    elfutils \
    g++ \
    g++-multilib \
    gcc-multilib \
    gdb \
    gdb-multiarch \
    git \
    gnupg \
    graphviz \
    iwyu \
    lcov \
    lib32z1 \
    libclang-dev \
    libncurses-dev \
    libtool \
    llvm-dev \
    lsb-release \
    make \
    ninja-build \
    openocd \
    picocom \
    pipx \
    protobuf-compiler \
    python-is-python3 \
    python3 \
    python3-dev \
    python3-pip \
    python3-venv \
    shellcheck \
    software-properties-common \
    ssh \
    tcl-dev \
    unzip \
    usbutils \
    valgrind \
    wget \
    xz-utils \
    zip \
    && rm -rf /var/lib/apt/lists/*

# Python libraries imported by project scripts
RUN python -m pip install \
    --break-system-packages \
    --no-cache-dir \
    grpcio-tools \
    intelhex \
    kconfiglib \
    protobuf \
    pycryptodome \
    pyelftools \
    python-gitlab

# Standalone Python development tools
RUN pipx install commitizen \
    && pipx install pre-commit \
    && pipx install gcovr \
    && pipx install ruff \
    && pipx install cmakelang \
    && pipx install codespell \
    && pipx install yamllint \
    && pipx install lizard

# LLVM and Clang development tools
RUN wget -q https://apt.llvm.org/llvm.sh -O /tmp/llvm.sh \
    && chmod +x /tmp/llvm.sh \
    && /tmp/llvm.sh ${CLANG_VERSION} \
    && apt-get update \
    && apt-get install -y --no-install-recommends \
    clang-format-${CLANG_VERSION} \
    clang-tidy-${CLANG_VERSION} \
    clang-tools-${CLANG_VERSION} \
    clangd-${CLANG_VERSION} \
    lld-${CLANG_VERSION} \
    && ln -sf /usr/bin/clang-${CLANG_VERSION} /usr/local/bin/clang \
    && ln -sf /usr/bin/clang++-${CLANG_VERSION} /usr/local/bin/clang++ \
    && ln -sf /usr/bin/clang-format-${CLANG_VERSION} /usr/local/bin/clang-format \
    && ln -sf /usr/bin/clang-tidy-${CLANG_VERSION} /usr/local/bin/clang-tidy \
    && ln -sf /usr/bin/clangd-${CLANG_VERSION} /usr/local/bin/clangd \
    && ln -sf /usr/bin/lld-${CLANG_VERSION} /usr/local/bin/lld \
    && rm -f /tmp/llvm.sh \
    && rm -rf /var/lib/apt/lists/*

# CppUTest
RUN git clone \
    --branch v4.0 \
    --depth 1 \
    --recursive \
    --shallow-submodules \
    https://github.com/cpputest/cpputest.git \
    /opt/cpputest \
    && cd /opt/cpputest \
    && autoreconf . -i \
    && ./configure \
    "CFLAGS=-m32" \
    "CXXFLAGS=-m32" \
    "LDFLAGS=-m32" \
    && make tdd -j"$(nproc)" \
    && find . \
    -maxdepth 1 \
    ! \( \
    -name '.' \
    -o -name 'lib' \
    -o -name 'include' \
    -o -name 'scripts' \
    \) \
    -exec rm -rf {} +

ENV CPPUTEST_HOME=/opt/cpputest
ENV PATH=/opt/cpputest/scripts:${PATH}

# CppUMockGen
RUN git clone \
    --branch v0.6 \
    --depth 1 \
    --recurse-submodules \
    --shallow-submodules \
    https://github.com/jgonzalezdr/CppUMockGen.git \
    /tmp/cppumockgen \
    && cmake \
    -S /tmp/cppumockgen \
    -B /tmp/cppumockgen/build \
    -DCMAKE_BUILD_TYPE=Release \
    -DLibClang_HOME=/usr/lib/llvm-18 \
    -DCppUTest_HOME=${CPPUTEST_HOME} \
    && cmake \
    --build /tmp/cppumockgen/build \
    --parallel "$(nproc)" \
    && install \
    -m 755 \
    /tmp/cppumockgen/build/app/CppUMockGen \
    /usr/local/bin/CppUMockGen \
    && CppUMockGen --version \
    && rm -rf /tmp/cppumockgen

WORKDIR /usr

# ARM GNU Toolchain
RUN wget \
    -q \
    --show-progress \
    --progress=bar:force:noscroll \
    ${GCC_DOWNLOAD_REPO}/${GCC_ARM_VERSION}/${GCC_ARM_PACKAGE}.tar.xz \
    -O /tmp/arm-none-eabi.tar.xz \
    && tar -xJf /tmp/arm-none-eabi.tar.xz -C /usr \
    && rm -f /tmp/arm-none-eabi.tar.xz

ENV GCC_PATH=/usr/${GCC_ARM_PACKAGE}
ENV PATH=${GCC_PATH}/bin:${PATH}

# Verify core development tools
RUN python --version \
    && python3 --version \
    && python -m pip --version \
    && cmake --version \
    && ninja --version \
    && clang --version \
    && clang-format --version \
    && clang-tidy --version \
    && clangd --version \
    && cppcheck --version \
    && arm-none-eabi-gcc --version \
    && arm-none-eabi-g++ --version \
    && arm-none-eabi-size --version \
    && arm-none-eabi-gdb --version \
    && protoc --version \
    && python -m grpc_tools.protoc --version \
    && CppUMockGen --version

# Verify quality and automation tools
RUN cz version \
    && pre-commit --version \
    && gcovr --version \
    && ruff --version \
    && cmake-format --version \
    && codespell --version \
    && yamllint --version \
    && lizard --version \
    && shellcheck --version \
    && openocd --version \
    && picocom --help >/dev/null \
    && valgrind --version \
    && pahole --version \
    && eu-readelf --version

WORKDIR /workspace
