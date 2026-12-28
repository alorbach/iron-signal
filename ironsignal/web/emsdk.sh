#!/bin/sh
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
# Installs the Emscripten SDK that build.sh is tested with.  emsdk.sh <folder>
set -eu
version=7.0.5 commit=5ae2b4675db7bf3f066f9b2c74f6e45837e2c0dd
git clone -q --depth 1 -b $version https://github.com/emscripten-core/emsdk "$1"
[ "$(git -C "$1" rev-parse HEAD)" = $commit ] || { echo "emsdk $version is not the known commit" >&2; exit 1; }
"$1/emsdk" install $version
"$1/emsdk" activate $version
