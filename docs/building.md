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

## Linux AppImage

The AppImage builds in its own image, `docker/appimage/Dockerfile` (Ubuntu 22.04, so the AppImage runs with
glibc 2.35 and later). `tools/release/appimage-build.sh` configures and builds
the game with the defaults of the Ubuntu compiler (`-Wformat`, `_FORTIFY_SOURCE=2`) and `-Werror`:

```sh
docker build --platform linux/arm64 -t lithtech-tron-appimage:arm64 -f docker/appimage/Dockerfile docker
docker run --rm --platform linux/arm64 -e LT_GIT_COMMIT="$(tools/build/git-commit.sh)" -v "$PWD":/src -w /src \
  lithtech-tron-appimage:arm64 tools/release/appimage-build.sh build-appimage-arm64
RELEASE_STEP=parts RELEASE_TARGETS=appimage-arm64 RELEASE_NO_BUILD=1 tools/release/make-release.sh v0.0.0-local
tools/release/test-appimage.sh dist/v0.0.0-local/tron2-v0.0.0-local-linux-arm64.AppImage ubuntu:22.04
```

For x86_64, use `--platform linux/amd64`, the tag `lithtech-tron-appimage` and the build dir `build-appimage`.
`tools/release/appimage.sh` makes the AppImage: the files of the Linux archive, the launcher as `AppRun`, and
each library that the game needs, except the libraries of the AppImage excludelist (glibc, libstdc++, X11, ALSA...)
and the Vulkan loader. `share/build-info.txt` in the AppImage gives the glibc floor and the host libraries.
`test-appimage.sh` starts it in a plain container with the retail data mounted read-only, and the test bot waits
for m01-01.

## Continuous integration and releases

GitHub Actions runs `.github/workflows/ci.yml` on each push and pull request, on GitHub-hosted runners:

| Job | Runner | What it does |
|---|---|---|
| Save versions | `ubuntu-24.04` | `tools/build/check-save-versions.sh` against the base of the pull request, or the commit before the push |
| Linux tarball x86_64, arm64 | `ubuntu-24.04`, `ubuntu-24.04-arm` | the `docker/linux` image (layers cached), the build, the archive, `tools/build/run-tests.sh` |
| Linux AppImage x86_64, arm64 | the same | the `docker/appimage` image, the build, the AppImage, the unit tests |
| macOS arm64 | `macos-15` | the Homebrew libraries, the build (FFmpeg and the downloads cached), `Tron.app` |
| Browser | `ubuntu-24.04-arm` | `platform/web/build.sh`, the web archive |

Each build job runs `make-release.sh` with `RELEASE_STEP=parts`, so it also runs the release checks: the retail data
check (against `tools/release/retail-sha256.txt`, no retail data in CI) and the build machine path check. The jobs
are in `.github/workflows/build.yml`. A new push cancels the run of the same branch or pull request.

`.github/workflows/release.yml` runs on a pushed tag `v*`, or by hand (Actions → Release → Run workflow, with a
version). It runs the same build jobs, then `make-release.sh` with `RELEASE_STEP=finish` (release notes, `SHA256SUMS`,
the checks of all files), and uploads everything to a **draft** release. Publish the draft by hand.
The macOS app needs macOS 15 or later. CMake builds for macOS 15 by default (`CMAKE_OSX_DEPLOYMENT_TARGET`, FFmpeg
too), and the Homebrew libraries of the `macos-15` runner have the same floor. Homebrew on a newer Mac builds its
libraries for that Mac (nanobrew on macOS 26 gives SDL2, SDL3, OpenAL Soft and mpg123 with minos 26.0):
`make-release.sh` then stops and names them. The official macOS app comes from the release workflow;
`MACOS_MIN=26.0` makes a local test package.

The retail hash list changes only with the retail files: `tools/release/retail-sha256.sh ~/games/tron2 >
tools/release/retail-sha256.txt`. It holds hashes only, no file names.

## Rules for changes

- The build keeps `-Werror` where the CMake files set it. Do not add `-fpermissive`.
- A change to the save format adds a line to `game/shared/TronSaveVersionList.h`:
  read [save-versions.md](save-versions.md).
- The game logs the git commit of the build and writes it next to each save. A Docker build
  gets the commit from `tools/build/git-commit.sh`, because git in the container cannot read
  the `.git` of a worktree.
