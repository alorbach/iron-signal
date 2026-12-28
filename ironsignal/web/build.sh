#!/bin/sh
# Builds the browser version. Usage: build.sh <data folder with *.mix and models.bin> <output folder>
# With - in place of the data folder it only compiles the program, to check a change without the game data.
# IRONSIGNAL_SERVER=https://HOST names the online server when the page will lie on another address, for example GitHub Pages.
# IRONSIGNAL_LEGAL=<folder> has legal notice and privacy policy, see lobby/legal.py. It names a person and belongs into no repository.
# Needs an activated Emscripten SDK (tested with 7.0.5), CMake and Ninja.
set -eu
server=${IRONSIGNAL_SERVER:-}
if [ -n "$server" ] && ! printf %s "$server" | grep -Eqx 'https://[A-Za-z0-9.-]+(:[0-9]+)?'; then
    echo "IRONSIGNAL_SERVER has to look like https://play.example.org, without a slash at the end" >&2; exit 1
fi
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
data=$1; [ "$data" = - ] || data=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)

mkdir -p "$out/build" "$out/files"
# Music, voices, paintings and the texts read aloud do not hold up the start: js/engine.js loads them later.
[ "$data" = - ] || python3 "$here/../assetgen/light.py" "$data" "$out/files" --web
cp "$here/redalert.ini" "$out/files/"
# The folder that lobby/js/engine.js keeps in the database of the browser.
printf '\n[Paths]\nUserPath=/user\n' >> "$out/files/redalert.ini"
# Emscripten brings its own OpenAL; CMake only wants to see a library.
[ -f "$out/build/libalstub.a" ] || { echo "int iron_signal_unused;" > "$out/build/stub.c"
    emcc -c "$out/build/stub.c" -o "$out/build/stub.o" && emar rcs "$out/build/libalstub.a" "$out/build/stub.o"; }

flags="-lopenal -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=192MB -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536 -sSTACK_SIZE=2MB"
flags="$flags -sFORCE_FILESYSTEM -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sEXPORTED_RUNTIME_METHODS=callMain,FS,IDBFS -lidbfs.js --preload-file $out/files@/"
sysroot=$(em-config CACHE)/sysroot
[ -f "$out/build/build.ninja" ] || emcmake cmake -G Ninja -S "$root" -B "$out/build" -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_VANILLATD=OFF -DBUILD_TOOLS=OFF -DCMAKE_CXX_FLAGS=-sUSE_SDL=2 -DCMAKE_C_FLAGS=-sUSE_SDL=2 \
    -DSDL2_LIBRARY=-sUSE_SDL=2 -DSDL2_INCLUDE_DIR="$sysroot/include/SDL2" \
    -DOPENAL_LIBRARY="$out/build/libalstub.a" -DOPENAL_INCLUDE_DIR="$sysroot/include/AL" \
    -DCMAKE_EXE_LINKER_FLAGS="$flags"
rm -f "$out/build/vanillara.js" "$out/build/vanillara.data" # New data alone has to be packed as well.
ninja -C "$out/build" ${JOBS:+-j$JOBS} vanillara.js
[ "$data" != - ] || { echo "The program compiles"; exit 0; }
mkdir -p "$out/site"
cp -r "$here/../lobby/index.html" "$here/../lobby/lobby.css" "$here/../lobby/credits.txt" "$here/../lobby/backdrop.svg" "$here/../lobby/js" "$here/../lobby/maps" "$here/../lobby/art" "$here/../lobby/fonts" "$out/site/"
python3 "$here/../lobby/version.py" "$data" "$out/site/js/version.js"
python3 "$here/../lobby/legal.py" "$out/site" "${IRONSIGNAL_LEGAL:-}"
[ -z "$server" ] || echo "export const SERVER = '$server'; // Written by web/build.sh." > "$out/site/js/address.js"
cp "$out/build/vanillara.js" "$out/build/vanillara.wasm" "$out/build/vanillara.data" "$out/site/"
rm -rf "$out/site/music" && cp -r "$data/music" "$out/site/"
cp "$data/speech.mix" "$out/site/music/voices.mix"
mkdir -p "$out/site/paintings" && cp "$data"/art/*.jpg "$out/site/paintings/"
rm -rf "$out/site/story" && cp -r "$data/story" "$out/site/" && rm -f "$out/site/story/list.json"
echo "Ready: $out/site"
