# Miracle G5: Docker-only pinned Linux/x86-64 reference environment.
# The single-platform digest is the official Ubuntu 22.04 amd64 image.
FROM --platform=linux/amd64 ubuntu:22.04@sha256:08ea48a03a3e78ebc7cd526e6a275053223aadd88bfc09cc49b06d5281525fde

ARG DEBIAN_FRONTEND=noninteractive
ARG CXX29_SNAPSHOT=cxx29-2026.12.01.1
ARG CXX29_REVISION=26d881b3f3769abc6b0482ff6bf5b90073355d70
ARG CXX29_ASSET=clang-cxx29-2026.12.01.1-linux-x86_64
ARG CXX29_ARCHIVE_SHA256=8f86e5ce080fb69fdcb709c55fc6a42f1359bcf9cac8cb0fbe388bf3a99807fd
ARG CXX29_MANIFEST_SHA256=f886e1e083cbe895514dafb6ed9510c62bf4d8067ca2ce136fb8c748f05cb334
ARG CXX29_SUMS_SHA256=d21d8af772ae30d9911a776c916e71158827a63062041d203f740900026c71d9
ARG NVIM_VERSION=0.12.5
ARG NVIM_SHA256=bce0f56eda1f1b1db6eee8f4133d7a38813ea07933837dd1777411ca384c6875
ARG NINJA_VERSION=1.13.2
ARG NINJA_SHA256=5749cbc4e668273514150a80e387a957f933c6ed3f5f11e03fb30955e2bbead6
ARG CMAKE_VERSION=4.4.3
ARG CMAKE_SHA256=d6c83076c575bc00b823522ac974bda66d0af05d6ddc30e739c12385cf32c6cc

# Ubuntu's build-essential/libc6-dev supply the C runtime crt*.o and native
# linker support files, NOT an alternate selected C++ compiler/standard library.
# The reference compiler, its matching libc++ and CMake are SHA-256 pinned.
RUN set -eux; \
    apt-get update; \
    apt-get install -y --no-install-recommends \
      bash build-essential libc6-dev ca-certificates curl git ninja-build python3 python3-venv \
      zstd tar xz-utils sudo \
      libstdc++6 libgcc-s1 libatomic1 zlib1g libzstd1 libxml2 \
      libz3-4 libedit2 libtinfo6 libncurses6 libssl3; \
    rm -rf /var/lib/apt/lists/*

# The checksum, release manifest, and archive are verified independently.
# Toolchain is installed as a coherent unit, without system clang/libstdc++.
COPY scripts/ci/verify-reference-toolchain.py /usr/local/libexec/verify-reference-toolchain.py
RUN set -eux; \
    install -d /opt/cxx29 /tmp/cxx29-download; \
    cd /tmp/cxx29-download; \
    for extension in tar.zst manifest.json SHA256SUMS; do \
      curl --fail --location --retry 3 --silent --show-error \
        "https://github.com/spwn02/clang-cxx26/releases/download/$CXX29_SNAPSHOT/$CXX29_ASSET.$extension" \
        -o "$CXX29_ASSET.$extension"; \
    done; \
    printf '%s  %s\n' "$CXX29_ARCHIVE_SHA256" "$CXX29_ASSET.tar.zst" | sha256sum --check; \
    printf '%s  %s\n' "$CXX29_MANIFEST_SHA256" "$CXX29_ASSET.manifest.json" | sha256sum --check; \
    printf '%s  %s\n' "$CXX29_SUMS_SHA256" "$CXX29_ASSET.SHA256SUMS" | sha256sum --check; \
    sha256sum --check "$CXX29_ASSET.SHA256SUMS"; \
    python3 /usr/local/libexec/verify-reference-toolchain.py \
      --manifest "$CXX29_ASSET.manifest.json" \
      --snapshot "$CXX29_SNAPSHOT" \
      --revision "$CXX29_REVISION"; \
    tar --use-compress-program=unzstd -xf "$CXX29_ASSET.tar.zst" -C /opt/cxx29; \
    root="/opt/cxx29/clang-$CXX29_SNAPSHOT"; \
    cmp "$CXX29_ASSET.manifest.json" "$root/share/clang-cxx29/manifest.json"; \
    python3 /usr/local/libexec/verify-reference-toolchain.py \
      --manifest "$root/share/clang-cxx29/manifest.json" \
      --snapshot "$CXX29_SNAPSHOT" --revision "$CXX29_REVISION" --root "$root"; \
    rm -rf /tmp/cxx29-download

RUN set -eux; \
    curl --fail --location --retry 3 --silent --show-error \
      "https://github.com/Kitware/CMake/releases/download/v$CMAKE_VERSION/cmake-$CMAKE_VERSION-linux-x86_64.tar.gz" \
      -o /tmp/cmake.tar.gz; \
    printf '%s  %s\n' "$CMAKE_SHA256" /tmp/cmake.tar.gz | sha256sum --check; \
    install -d /opt/cmake; \
    tar -xzf /tmp/cmake.tar.gz --strip-components=1 -C /opt/cmake; \
    rm /tmp/cmake.tar.gz; \
    /opt/cmake/bin/cmake --version

# Ubuntu 22.04 ships Ninja 1.10, which cannot generate C++ modules.
# Use the SHA-256-pinned upstream Ninja binary needed by CMake 4.4.
RUN set -eux; \
    curl --fail --location --retry 3 --silent --show-error \
      "https://github.com/ninja-build/ninja/releases/download/v$NINJA_VERSION/ninja-linux.zip" \
      -o /tmp/ninja.zip; \
    printf '%s  %s\n' "$NINJA_SHA256" /tmp/ninja.zip | sha256sum --check; \
    install -d /opt/ninja; \
    python3 -m zipfile -e /tmp/ninja.zip /opt/ninja; \
    chmod 0755 /opt/ninja/ninja; \
    rm /tmp/ninja.zip; \
    /opt/ninja/ninja --version

# Modern Neovim is needed for current LSP/plugins; Ubuntu 22.04 ships 0.6.
# Install the verified official release tarball, not a mutable stable tag.
RUN set -eux; \
    curl --fail --location --retry 3 --silent --show-error \
      "https://github.com/neovim/neovim/releases/download/v$NVIM_VERSION/nvim-linux-x86_64.tar.gz" \
      -o /tmp/nvim.tar.gz; \
    printf '%s  %s\n' "$NVIM_SHA256" /tmp/nvim.tar.gz | sha256sum --check; \
    tar -xzf /tmp/nvim.tar.gz -C /opt; \
    rm /tmp/nvim.tar.gz; \
    /opt/nvim-linux-x86_64/bin/nvim --version

ENV CXX29_TOOLCHAIN_ROOT=/opt/cxx29/clang-cxx29-2026.12.01.1
ENV CXX29_CMAKE_TOOLCHAIN_FILE=/opt/cxx29/clang-cxx29-2026.12.01.1/share/clang-cxx29/toolchain.cmake
ENV CC=/opt/cxx29/clang-cxx29-2026.12.01.1/bin/clang
ENV CXX=/opt/cxx29/clang-cxx29-2026.12.01.1/bin/clang++
ENV PATH="/opt/nvim-linux-x86_64/bin:/opt/ninja:/opt/cmake/bin:/opt/cxx29/clang-cxx29-2026.12.01.1/bin:${PATH}"
ENV LD_LIBRARY_PATH=/opt/cxx29/clang-cxx29-2026.12.01.1/lib/x86_64-unknown-linux-gnu
ENV LANG=C.UTF-8

# Default non-root Docker user; bind mounts may override to matching host UID/GID.
RUN useradd --create-home --uid 1000 --shell /bin/bash miracle \
    && install -d -o miracle -g miracle /workspace/Miracle
USER miracle
WORKDIR /workspace/Miracle
CMD ["bash"]
