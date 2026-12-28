#!/usr/bin/env bash
# Installs what the build of the app needs on a computer that has the Android SDK (ANDROID_HOME) and a JDK, like the runners of
# GitHub, and builds SDL2 and OpenAL.  setup.sh <folder for Gradle>
set -euo pipefail
VERSION=8.14.3
NDK=28.2.13676358
here=$(cd "$(dirname "$0")" && pwd)
curl -sSfL -o gradle.zip "https://services.gradle.org/distributions/gradle-$VERSION-bin.zip"
echo "bd71102213493060956ec229d946beee57158dbd89d0e62b91bca0fa2c5f3531  gradle.zip" | sha256sum -c --quiet -
unzip -q gradle.zip && rm gradle.zip && mv "gradle-$VERSION" "$1"
(set +o pipefail; yes | "$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" "platforms;android-36" "build-tools;36.0.0" "ndk;$NDK" > /dev/null)
export ANDROID_NDK_HOME=$ANDROID_HOME/ndk/$NDK
JOBS=${JOBS:-4} bash "$here/fetch-deps.sh"
cmake=$(command -v cmake)
echo "cmake.dir=${cmake%/bin/cmake}" >> "$here/local.properties"
# The runners of GitHub name an older NDK in this variable, and app/build.gradle follows it in the later steps of the job.
if [ -n "${GITHUB_ENV:-}" ]; then echo "ANDROID_NDK_HOME=$ANDROID_NDK_HOME" >> "$GITHUB_ENV"; fi
