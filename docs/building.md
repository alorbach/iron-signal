# Building Iron Signal

The game consists of one engine for all devices and a start page in HTML around it. In the browser the engine runs as WebAssembly, in the
Android app as a native library.

## What lies where

| Folder | Contents |
| --- | --- |
| `redalert/` | the game: rules, units, computer players, campaign, interface (`hud.cpp`, `touchbar.cpp`, `minimap.cpp`, `sheet.cpp`), 3D view (`scene3d.cpp`) |
| `common/` | what every game of the engine needs: files, sound, input, network |
| `tiberiandawn/` | the second game of Vanilla Conquer, unchanged in purpose and not built for Iron Signal |
| `ironsignal/render3d/` | the renderer (OpenGL ES 3 and WebGL 2) and its shaders |
| `ironsignal/lobby/` | start page, sign-in, lobby, ranking, see its [README](../ironsignal/lobby/README.md) |
| `ironsignal/android/` | the app, see its [README](../ironsignal/android/README.md) |
| `ironsignal/web/` | build of the browser version |
| `ironsignal/text/de.txt` | the German texts of the program |
| `ironsignal/data/`, `ironsignal/assetgen/` | packing and unpacking the game data |
| `ironsignal/tests/`, `tests/` | tests |

## Game data

Maps, missions, models, pictures, sounds and music are not in this repository. The engine needs data to start:

- the data folder of a published version of the game, or
- the files of your own copy of the original game.

Without any data you can still check that everything compiles.

## Linux

For a first look at a change. You need CMake, Ninja, a C++ compiler, SDL2 and OpenAL.

    sudo apt-get install cmake ninja-build g++ libsdl2-dev libopenal-dev
    cmake -G Ninja -S . -B build -DBUILD_VANILLATD=OFF
    ninja -C build vanillara

Start `build/vanillara` in the data folder.

## Browser

    sh ironsignal/web/emsdk.sh <folder for the SDK>
    . <folder for the SDK>/emsdk_env.sh
    sh ironsignal/web/build.sh <data folder> <output folder>

The page is in `<output folder>/site`. The pictures of the start page and the maps of the lobby belong to the game data as well;
`ironsignal/data/unpack.py` puts them in their places.

- `sh ironsignal/web/build.sh - <output folder>` only compiles, without game data.
- `IRONSIGNAL_SERVER=https://HOST` names the online server.
- `ironsignal/web/pages.py <output folder>/site` packs the large files for web space that does not do it, such as GitHub Pages.

## Android

See [ironsignal/android/README.md](../ironsignal/android/README.md). `-Pironsignal.server=https://HOST` names the online server.

App and page have to be built from the same sources and the same data, otherwise their players cannot meet in a match.

## Tests

    cmake -G Ninja -S . -B build -DBUILD_VANILLATD=OFF -DBUILD_TESTS=ON
    ninja -C build && ctest --test-dir build --output-on-failure
    node --test ironsignal/tests/lobby_test.mjs
    python3 ironsignal/tests/unpack_test.py
    python3 ironsignal/tests/legal_test.py

[check.yml](../.github/workflows/check.yml) runs them for every change and compiles the browser version and the app, all without game data.
[release.yml](../.github/workflows/release.yml) builds a version when a tag `v<versionCode>` is pushed; its first lines name the settings it needs.

## Contributing

What players notice belongs into the changelog, `ironsignal/lobby/js/changes.js`, in German and English. Changes of the rules also belong into [RULE_CHANGES.md](../RULE_CHANGES.md), with the reason and the way back. New texts of the program need a German
line in `ironsignal/text/de.txt`, those of the lobby stand in both languages in `ironsignal/lobby/js/i18n.js`. A new library needs an entry in
`ironsignal/lobby/legal.py` and in `ironsignal/lobby/credits.txt`.
