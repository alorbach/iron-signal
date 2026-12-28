# Iron Signal

Source code of the game Iron Signal for browsers and Android: the engine, the 3D renderer, the interface and the build files.

Iron Signal is a modified version of [Vanilla Conquer](https://github.com/TheAssemblyArmada/Vanilla-Conquer), which is based on the source
code that Electronic Arts released. It is an independent project, neither made nor endorsed by Electronic Arts. The changes began on
25 December 2026. [RULE_CHANGES.md](RULE_CHANGES.md) names the changes of the rules of the game.

Licence: GPLv3 with the additional terms of Electronic Arts, see [License.txt](License.txt). Parts of others keep the licence that
stands in their files.

## Not included

Maps, missions, models, pictures, sounds and music are works of their own and not under the GPL. The online server is not part of the
program either. The engine needs data to start: the data folder of a published version of the game, or the files of your own copy of
the original game.

## Building

Linux, for a first look:

    cmake -G Ninja -S . -B build -DBUILD_VANILLATD=OFF && ninja -C build vanillara

Browser: `ironsignal/web/build.sh <data folder> <output folder>` with Emscripten. For web space that does not pack files, such as
GitHub Pages, `ironsignal/web/pages.py <output folder>/site` packs the large ones. Android: [ironsignal/android/README.md](ironsignal/android/README.md).
Address of the online server: `IRONSIGNAL_SERVER` for the browser, `-Pironsignal.server` for Android.

`ironsignal/data/build.sh` packs the game data from its own repository, `ironsignal/data/unpack.py` unpacks a package for these builds. Without
data, `ironsignal/web/build.sh - <output folder>` checks that the browser version compiles. The CI in `.github/workflows` does the same.
