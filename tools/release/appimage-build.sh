#!/bin/bash
# Runs in the AppImage build image (docker/appimage/Dockerfile): configures and builds the game for the AppImage.
#   appimage-build.sh <build dir>
set -euo pipefail
build=${1:?usage: appimage-build.sh <build dir>}
if [ ! -f "$build/build.ninja" ]; then
  cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release
fi
ninja -C "$build"
