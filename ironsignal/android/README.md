# Iron Signal for Android

Debug APK for `arm64-v8a`, application id `org.ironsignal.game` (provisional),
minSdk 26, target/compile SDK 36, 16 KB page alignment.

## Build

Needed: JDK 17 or newer, Gradle 8.14 (no wrapper is committed), CMake 3.25+,
Ninja, Android NDK r28c (28.2.13676358), SDK packages `platforms;android-36` and
`build-tools;36.0.0`, and for the game data a host build of `vanillamix`
(`BUILD_TOOLS=ON`) plus Python 3 with NumPy and Pillow.

```sh
export ANDROID_HOME=/path/to/sdk
export ANDROID_NDK_HOME=/path/to/android-ndk-r28c
sdkmanager "platforms;android-36" "build-tools;36.0.0"

# from the repository root: game data (all file names lower case)
python3 ironsignal/assetgen/build.py /path/to/vanillamix /path/to/gamedata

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
- `TlsTunnel` gives the engine an encrypted connection to a `wss://` server.
- `GameActivity` (an `SDLActivity`, own process) fills the screen and keeps
  only the display cutout free. The engine adapts to any landscape shape.
- In the background SDL blocks the game thread (simulation stops) and
  `android_platform.cpp` pauses the OpenAL device. Back acts as Escape.
- "Import data" (long press on the app icon, or `GameActivity.openImportScreen()`
  from native code) copies the player's own Red Alert files into
  `files/original` through the Storage Access Framework.

## Limits

- Not yet run on a device or emulator.
- Imported files are only stored; the engine does not load `files/original` yet.
- The import check reads the MIX header structure. Encrypted headers (as used by
  the original main archives) are not decrypted, so their contents are not
  verified. Size limits are generous estimates and untested with original files.
- Touch input is SDL's plain mouse emulation: a tap is a left click, there is no
  right click or two finger scrolling yet.
- Background blocking also stalls a network game; peers will see a time-out.
