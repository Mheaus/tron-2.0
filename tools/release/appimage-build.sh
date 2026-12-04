#!/bin/bash
# Runs in the AppImage build image (docker/appimage/Dockerfile): configures and builds the game for the AppImage.
#   appimage-build.sh <build dir>
# The Ubuntu GCC turns on -Wformat and _FORTIFY_SOURCE=2 by default, the Debian GCC of the development image does not.
# With them, -Werror stops on warnings that the Debian build does not give. The flags below restore the Debian defaults.
set -euo pipefail
build=${1:?usage: appimage-build.sh <build dir>}
if [ ! -f "$build/build.ninja" ]; then
  CFLAGS="-U_FORTIFY_SOURCE -Wno-format" CXXFLAGS="-U_FORTIFY_SOURCE -Wno-format" \
    cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release
fi
ninja -C "$build"
