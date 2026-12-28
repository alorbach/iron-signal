#!/bin/sh
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
# Builds the package of game data from a checkout of the private repository that holds its sources.
#   build.sh <checkout of the game data> <package.zip>
# Needs CMake, Ninja, SDL2, OpenAL, the fonts DejaVu and the Python packages of requirements.txt. The builds for the browser and for
# Android need the same package, so that players of both can meet (lobby/version.py).
# In public logs nothing of the private sources may appear: with CI set only the result is shown, no message of the generators.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
source=$(cd "$1" && pwd)
package=$2
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cmake -G Ninja -S "$root" -B "$work/tool" -DCMAKE_BUILD_TYPE=Release -DBUILD_VANILLATD=OFF -DBUILD_VANILLARA=OFF -DBUILD_TOOLS=ON > /dev/null
ninja -C "$work/tool" vanillamix > /dev/null
make() { IRONSIGNAL_ENGINE=$root python3 "$source/ironsignal/assetgen/build.py" "$work/tool/vanillamix" "$work/data" &&
    IRONSIGNAL_ENGINE=$root python3 "$source/ironsignal/assetgen/package.py" "$work/data" "$package"; }
if [ -n "${CI:-}" ]; then
    make > "$work/log" 2>&1 || { echo "The game data could not be built. Run this script on your own computer to see why." >&2; exit 1; }
    tail -n 1 "$work/log"
else
    make
fi
