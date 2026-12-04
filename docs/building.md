# Building the Tron 2.0 port

One CMake project builds the LithTech engine and the Tron 2.0 game code for three platforms.
Tron is the only game target. Its code is in `game/`; the engine is in `engine/` and the platform code in `platform/`.

| Platform | Renderer | Where it builds | Details |
|---|---|---|---|
| Linux amd64 and arm64 | Direct3D 9 on dxvk-native (Vulkan) | the `lithtech-tron-build` Docker image | [linux.md](linux.md) |
| macOS (Apple Silicon) | Direct3D 9 on the in-tree GL ES 3 shim, over ANGLE (Metal) | the host, with Ninja | [macos.md](macos.md) |
| Browser (WebAssembly) | the same GL ES 3 shim, on WebGL 2 | the pinned `emscripten/emsdk` Docker image | [browser.md](browser.md) |

All builds need the git submodules (`json`, `cppcodec`) and Node.js: the build generates the string
table of `CRes` (`engine/libs/DynRes/rc-parser.mjs`) and the Direct3D 9 base classes of the shim
(`platform/gles/gen-d3d9-unsupported.mjs`) with Node.js scripts.

```sh
git submodule update --init --recursive
```

## Linux (Docker)

```sh
docker build --platform linux/arm64 -t lithtech-tron-build:arm64 docker/linux
docker run --rm --platform linux/arm64 -e LT_GIT_COMMIT="$(tools/build/git-commit.sh)" -v "$PWD":/src -w /src \
  lithtech-tron-build:arm64 bash -c '
  cmake -S . -B build-tron-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build-tron-arm64'
```

For amd64, build the image with `--platform linux/amd64 -t lithtech-tron-build` and use the
build dir `build-tron`. The image has dxvk-native, Mesa lavapipe, Xvfb and noVNC, so the game
also runs in the container. [linux.md](linux.md) tells how to make the run dir and play.

## macOS

```sh
nb install cmake ninja pkg-config sdl2 openal-soft mpg123   # and Node.js
cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build-macos
```

The first CMake run downloads the pinned dependencies (Direct3D 9 headers, Khronos headers, ANGLE,
the FFmpeg source) and checks their SHA-256. [macos.md](macos.md) has the run dir, the
application bundle and the options.

## Browser

```sh
platform/web/build.sh
platform/web/run/boot-browser.sh 75 boot
```

The toolchain runs in Docker. [browser.md](browser.md) has the build options, the page, the
harness scenarios and the known limits.

## Rules for changes

- The build keeps `-Werror` where the CMake files set it. Do not add `-fpermissive`.
- A change to the save format adds a line to `game/shared/TronSaveVersionList.h`:
  read [save-versions.md](save-versions.md).
- The game logs the git commit of the build and writes it next to each save. A Docker build
  gets the commit from `tools/build/git-commit.sh`, because git in the container cannot read
  the `.git` of a worktree.
