# The C++ tools, and nothing of the project. core/run builds this again whenever this file changes.
# It starts small, as Docker's own download of this image is the one that can't be made to carry on after a stall.
FROM ubuntu:24.04@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09

# Downloads give up on a stalled connection and carry on from where they were, for a few minutes before failing.
# get <url> <file> <sha256>, and again <command> for anything else
COPY --chmod=755 <<'END' /usr/local/bin/again
#!/bin/sh
for try in 1 2 3 4 5 6 7 8 9 10; do
  "$@" && exit
  echo "Interrupted, trying again" >&2
  sleep $((try * 3))
done
exit 1
END
COPY --chmod=755 <<'END' /usr/local/bin/get
#!/bin/sh
set -eu
again curl -fsSL -C - --connect-timeout 15 --speed-limit 5000 --speed-time 20 -o "$2" "$1"
echo "$3  $2" | sha256sum -c -
END
# apt carries on too, but would take a list it couldn't download as only a warning
COPY <<'END' /etc/apt/apt.conf.d/80-recover
Acquire::Retries "5";
Acquire::http::Timeout "20";
Acquire::https::Timeout "20";
APT::Update::Error-Mode "any";
APT::Install-Recommends "false";
END

# Emscripten needs Python
RUN set -eu; \
    again apt-get update; \
    again apt-get install -y ca-certificates curl python3 xz-utils; \
    rm -rf /var/lib/apt/lists/*

# Emscripten's clang is for WebAssembly, so the native build has its own.
# libc++ rather than the system's library, as Emscripten uses it too.
RUN set -eu; \
    . /etc/os-release; \
    get https://apt.llvm.org/llvm-snapshot.gpg.key /etc/apt/trusted.gpg.d/llvm.asc 8b2a587ffd672c4687e7581dad4b2f6c1bb2ad6b480cd9771ba2ff48e0b8c75d; \
    echo "deb https://apt.llvm.org/$VERSION_CODENAME/ llvm-toolchain-$VERSION_CODENAME-23 main" > /etc/apt/sources.list.d/llvm.list; \
    again apt-get update; \
    again apt-get install -y \
      clang-23 clang-format-23 clang-tidy-23 clangd-23 lld-23 llvm-23 \
      libc++-23-dev libc++abi-23-dev libclang-rt-23-dev; \
    rm -rf /var/lib/apt/lists/*

# Emscripten 7.0.5 and the Node it comes with, laid out as in its own image, emscripten/emsdk.
# The long number is what 7.0.5 is called in emscripten-releases-tags.json, in the emsdk repo.
RUN set -eu; \
    case $(uname -m) in \
      aarch64) \
        emscripten=-arm64; emscripten_hash=d19f4fec77700404906aa4a09a423e4f703c50832ef11761afb3b55cf78758ad; \
        node=arm64; node_hash=01443c1e1a29e531ccad5a46fefa6df490d2189c49f7955904aecdbb0fe86fdc;; \
      x86_64) \
        emscripten=; emscripten_hash=7f9040402eddaa48a673ba1d4268a83b3271222fe6534d7d579f8607e715ebd0; \
        node=x64; node_hash=14b342e71204f811bde6153be8e04b62aef63c236fef92b55f9c83154b409647;; \
    esac; \
    get "https://storage.googleapis.com/webassembly/emscripten-releases-builds/linux/0c579737e35d4ae5609d3984dbda51ac113f7dff/wasm-binaries$emscripten.tar.xz" /tmp/emscripten.tar.xz $emscripten_hash; \
    get "https://nodejs.org/dist/v24.19.0/node-v24.19.0-linux-$node.tar.xz" /tmp/node.tar.xz $node_hash; \
    mkdir -p /emsdk/upstream /emsdk/node; \
    tar xJf /tmp/emscripten.tar.xz -C /emsdk/upstream --strip-components=1 --no-same-owner; \
    tar xJf /tmp/node.tar.xz -C /emsdk/node --strip-components=1 --no-same-owner; \
    printf "%s = '\$CFGDIR/%s'\n" \
      NODE_JS node/bin/node LLVM_ROOT upstream/bin BINARYEN_ROOT upstream EMSCRIPTEN_ROOT upstream/emscripten > /emsdk/.emscripten; \
    : "Emscripten checks itself the first time it runs, and keeps the result in its cache"; \
    /emsdk/upstream/emscripten/emcc --version; \
    chmod -R a+rwX /emsdk/upstream/emscripten/cache; \
    rm /tmp/emscripten.tar.xz /tmp/node.tar.xz

RUN set -eu; \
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

ENV EMSDK=/emsdk
ENV PATH=/usr/lib/llvm-23/bin:/opt/cmake/bin:/emsdk/upstream/emscripten:/emsdk/node/bin:$PATH
