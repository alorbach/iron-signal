# Iron Signal for Android

The game as an app for `arm64-v8a`, application id `org.ironsignal.game`, from Android 8 (minSdk 26), target and compile SDK 36, 16 KB
page alignment. Players find the finished app under [Releases](https://github.com/xcodez-games/iron-signal/releases/latest); the
[player's guide](../../docs/guide.md) explains the controls. This page is about building it.

## Build

Needed: JDK 17 or newer, Gradle 8.14 (no wrapper is committed), CMake 3.25+,
Ninja, Android NDK r28c (28.2.13676358), SDK packages `platforms;android-36` and
`build-tools;36.0.0`, and the game data, which are not in this repository (see [docs/building.md](../../docs/building.md#game-data)).
`setup.sh <folder for Gradle>` installs Gradle, the SDK packages and the libraries, as the CI does.

```sh
export ANDROID_HOME=/path/to/sdk
export ANDROID_NDK_HOME=/path/to/android-ndk-r28c
sdkmanager "platforms;android-36" "build-tools;36.0.0"

# from the repository root: game data out of a package of ironsignal/data/build.sh
python3 ironsignal/data/unpack.py data.zip /path/to/gamedata

cd ironsignal/android
./fetch-deps.sh          # SDL2 2.32.10 and OpenAL Soft 1.24.3 into ./deps
gradle assembleDebug testDebugUnitTest -Pironsignal.gameData=/path/to/gamedata
```

Add `-Pironsignal.server=https://HOST` to preset the address of the online server.
When music, story and the notice about a new version lie somewhere else, add `-Pironsignal.files=https://HOST` as well.

Result: `app/build/outputs/apk/debug/app-debug.apk`, signed with the SDK's
default debug key. Install with `adb install -r app-debug.apk`.

If CMake or Ninja are not found, add `cmake.dir=/usr` (or your prefix) to
`local.properties`.

## Checks

```sh
APK=app/build/outputs/apk/debug/app-debug.apk
$ANDROID_HOME/build-tools/36.0.0/zipalign -c -P 16 4 $APK
$ANDROID_HOME/build-tools/36.0.0/aapt2 dump badging $APK
# LOAD segments of every unpacked .so must be aligned to 0x4000
llvm-readelf -lW lib/arm64-v8a/*.so
```

## How it works

- `LauncherActivity` copies `assets/gamedata` to internal storage
  (`files/gamedata`) when the packaged manifest differs from the installed one.
  Ini and savegames live in `files/user` and survive updates. A first
  `redalert.ini` turns the intro and raw mouse input off.
- `LobbyActivity` shows the page of `ironsignal/lobby` and starts the game. Sign-in runs in the
  device's browser and returns as `ironsignal://auth`.
- `Updater` replaces the app by a newer version that the lobby has found (`REQUEST_INSTALL_PACKAGES`,
  `UPDATE_PACKAGES_WITHOUT_USER_ACTION`). `Download` goes on where a connection broke. A build for a store that
  forbids apps to update themselves has to leave both permissions and the offer out.
- `TlsTunnel` gives the engine an encrypted connection to a `wss://` server.
- `GameActivity` (an `SDLActivity`, own process) fills the screen and keeps
  only the display cutout free. The engine adapts to any landscape shape.
- In the background SDL blocks the game thread (simulation stops) and
  `android_platform.cpp` pauses the OpenAL device. Back acts as Escape.
- "Import data" (long press on the app icon, or `GameActivity.openImportScreen()`
  from native code) copies the player's own Red Alert files into
  `files/original` through the Storage Access Framework.

## Limits

- The engine does not load files imported from the original game yet (`files/original`).
- The import check reads the MIX header structure. Encrypted headers (as used by
  the original main archives) are not decrypted, so their contents are not
  verified. Size limits are generous estimates and untested with original files.
- Sending the app to the background stops the simulation, so a network game stalls as well and the other players will see a time-out.
