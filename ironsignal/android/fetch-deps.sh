#!/usr/bin/env bash
# Downloads the pinned SDL2 and OpenAL Soft sources, checks their SHA-256 and builds
# them for arm64-v8a into ./deps (ignored by git).
#
#   ANDROID_NDK_HOME   NDK r28c (required)
#   DEPS_TARBALL_DIR   optional: folder holding the two release tarballs already
#   JOBS               parallel build jobs (default 2)
set -euo pipefail

SDL_VERSION=2.32.10
SDL_SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
SDL_URL=https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL2-$SDL_VERSION.tar.gz
OAL_VERSION=1.24.3
OAL_SHA256=7e1fecdeb45e7f78722b776c5cf30bd33934b961d7fd2a11e0494e064cc631ce
OAL_URL=https://github.com/kcat/openal-soft/archive/refs/tags/$OAL_VERSION.tar.gz

: "${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME to the NDK r28c folder}"
grep -q '^Pkg.Revision *= *28\.2\.13676358' "$ANDROID_NDK_HOME/source.properties" || {
    echo "NDK r28c (28.2.13676358) required" >&2
    exit 1
}

HERE=$(cd "$(dirname "$0")" && pwd)
DEPS=$HERE/deps
mkdir -p "$DEPS/dl" "$DEPS/src" "$DEPS/build"

fetch() { # url sha256 filename
    local out=$DEPS/dl/$3
    if [ ! -f "$out" ]; then
        if [ -n "${DEPS_TARBALL_DIR:-}" ] && [ -f "$DEPS_TARBALL_DIR/$3" ]; then
            cp "$DEPS_TARBALL_DIR/$3" "$out.part"
        else
            curl -sSfL -o "$out.part" "$1"
        fi
        mv "$out.part" "$out"
    fi
    echo "$2  $out" | sha256sum -c --quiet - || {
        rm -f "$out"
        echo "checksum mismatch for $3" >&2
        exit 1
    }
}

fetch "$SDL_URL" $SDL_SHA256 SDL2-$SDL_VERSION.tar.gz
fetch "$OAL_URL" $OAL_SHA256 openal-soft-$OAL_VERSION.tar.gz

rm -rf "$DEPS/src" "$DEPS/build" "$DEPS/prefix"
mkdir -p "$DEPS/src" "$DEPS/build"
tar xzf "$DEPS/dl/SDL2-$SDL_VERSION.tar.gz" -C "$DEPS/src"
tar xzf "$DEPS/dl/openal-soft-$OAL_VERSION.tar.gz" -C "$DEPS/src"

build() { # name source-dir extra-cmake-args...
    local name=$1 src=$2
    shift 2
    cmake -G Ninja -S "$src" -B "$DEPS/build/$name" \
        -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_shared \
        -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX="$DEPS/prefix" \
        -DCMAKE_INSTALL_LIBDIR=lib "$@"
    cmake --build "$DEPS/build/$name" --parallel "${JOBS:-2}"
    cmake --install "$DEPS/build/$name"
}

build sdl2 "$DEPS/src/SDL2-$SDL_VERSION" -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF
build openal "$DEPS/src/openal-soft-$OAL_VERSION" \
    -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_TESTS=OFF -DALSOFT_NO_CONFIG_UTIL=ON

echo "dependencies installed in $DEPS/prefix"
