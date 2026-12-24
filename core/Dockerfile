# The C++ tools, and nothing of the project. core/run builds this again whenever this file changes.
FROM emscripten/emsdk:7.0.5@sha256:b65cf3fb6a6737d45401458342164e1e5a1f20b5917bc4dc6c445bae6a0f10c1

# Emscripten's clang is for WebAssembly, so the native build has its own.
# libc++ rather than the system's library, as Emscripten uses it too.
RUN set -eu; \
    . /etc/os-release; \
    curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key -o /etc/apt/trusted.gpg.d/llvm.asc; \
    echo "deb https://apt.llvm.org/$VERSION_CODENAME/ llvm-toolchain-$VERSION_CODENAME-23 main" > /etc/apt/sources.list.d/llvm.list; \
    apt-get update; \
    apt-get install -y --no-install-recommends \
      clang-23 clang-format-23 clang-tidy-23 clangd-23 lld-23 llvm-23 \
      libc++-23-dev libc++abi-23-dev libclang-rt-23-dev; \
    rm -rf /var/lib/apt/lists/*

# Downloads give up on a stalled connection and carry on from where they were
RUN set -eu; \
    get() { \
      for try in 1 2 3 4 5 6 7 8; do \
        curl -fsSL -C - --connect-timeout 15 --speed-limit 5000 --speed-time 20 -o "$2" "$1" && break; \
        echo "Interrupted, trying again"; sleep 3; \
      done; \
      echo "$3  $2" | sha256sum -c -; \
    }; \
    case $(uname -m) in \
      aarch64) \
        cmake=aarch64; cmake_hash=293b43e1be5c99147cdbe5eac3b217991df9da70657f45f04bf017d809faf553; \
        ninja=linux-aarch64; ninja_hash=fd2cacc8050a7f12a16a2e48f9e06fca5c14fc4c2bee2babb67b58be17a607fc;; \
      x86_64) \
        cmake=x86_64; cmake_hash=0a00a79ae6bf9f829d9b88a9b1a770db7a5d6fc188cc18cdec698916ec9c257a; \
        ninja=linux; ninja_hash=5749cbc4e668273514150a80e387a957f933c6ed3f5f11e03fb30955e2bbead6;; \
    esac; \
    get "https://github.com/Kitware/CMake/releases/download/v4.5.2/cmake-4.5.2-linux-$cmake.tar.gz" /tmp/cmake.tar.gz $cmake_hash; \
    get "https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-$ninja.zip" /tmp/ninja.zip $ninja_hash; \
    mkdir /opt/cmake; \
    tar xzf /tmp/cmake.tar.gz -C /opt/cmake --strip-components=1; \
    python3 -m zipfile -e /tmp/ninja.zip /usr/local/bin; \
    chmod +x /usr/local/bin/ninja; \
    rm /tmp/cmake.tar.gz /tmp/ninja.zip

ENV PATH=/usr/lib/llvm-23/bin:/opt/cmake/bin:$PATH
