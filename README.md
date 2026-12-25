# Tron 2.0 on Linux, macOS and the browser

[![CI](https://github.com/Mheaus/tron-2.0/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Mheaus/tron-2.0/actions/workflows/ci.yml)

![The Tron 2.0 logo over the City Hub of the Internet mission (m06-01), on macOS](docs/media/hero.jpg)

**To play, read [Getting started](docs/getting-started.md).** You need your own copy of Tron 2.0 for
Windows. Download a release for macOS, Linux (an AppImage for most distributions) or the browser, or build from source.

A source port of Tron 2.0 (Monolith Productions, 2003). The LithTech engine and the Tron game code
build with CMake and run with the retail game data on:

- **Linux** amd64 and arm64, with Direct3D 9 on dxvk-native (Vulkan). The build and the game run in
  a Docker image, so any Linux host or a Mac can use it.
- **macOS** on Apple Silicon, as native arm64 code. Direct3D 9 draws through an in-tree subset on
  OpenGL ES 3, which ANGLE runs on Metal.
- **The browser** (Chrome, Firefox, Safari), as WebAssembly with WebGL 2. The page reads the
  player's own retail files from local storage.

The port keeps the retail behaviour: the same data files, saves, menus, light cycle levels and AI.

## Screenshots

The macOS build, from the game's own frames.

![The City Hub of the Internet mission (m06-01)](docs/media/internet-hub.jpg)

![The first level (m01-01), with the HUD](docs/media/m01-01-hud.jpg)

| | |
|---|---|
| ![The main menu](docs/media/main-menu.jpg) | ![A disc hits an enemy and derezzes it](docs/media/disc-fight.jpg) |
| ![The subroutine screen](docs/media/subroutines.jpg) | ![A light cycle race in m02-01](docs/media/light-cycle-race.jpg) |

![The browser version in a Chrome tab](docs/media/browser.jpg)

A light cycle race in `m02-01`, and a disc throw:

![A light cycle race](docs/media/light-cycle-race.gif)
![A disc throw and a derez](docs/media/disc-throw.gif)

## Game data

The repository holds no game data. You need your own copy of the retail Tron 2.0 (PC), with
`Game.rez`, the `Gamep*.rez` patches, `Engine.REZ` and the `Movies` folder. The scripts look for it in
`~/games/tron2`, or in `TRON_GAME_DIR` for the Docker and browser scripts. They link or mount it
read-only and never copy it into the repository.

## Build and run

Read [docs/building.md](docs/building.md) first. Short version:

| Platform | Build | Run |
|---|---|---|
| Linux (Docker) | `docker build` of `docker/linux`, then CMake and Ninja in the container | `platform/linux/tron-play.sh start`, then <http://localhost:6080/vnc.html> |
| macOS | `cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build-macos` | `platform/macos/tron-rundir.sh`, then `./Lithtech` in the run dir, or `platform/macos/tron-app.sh` for a `Tron.app` |
| Browser | `platform/web/build.sh` | `platform/web/run/serve-host.sh`, or the headless harness `platform/web/run/boot-browser.sh` |

## Documentation

| Topic | File |
|---|---|
| Play: game files, releases, builds from source, saves, troubleshooting | [docs/getting-started.md](docs/getting-started.md) |
| Build on each platform | [docs/building.md](docs/building.md) |
| Linux in Docker: run, play, debug traces | [docs/linux.md](docs/linux.md) |
| macOS: run dir, app bundle, window, debug traces, the Direct3D 9 subset | [docs/macos.md](docs/macos.md) |
| Browser: build options, page, harness, limits | [docs/browser.md](docs/browser.md), [docs/browser-manual-tests.md](docs/browser-manual-tests.md) |
| Test bot and light cycle autopilot | [docs/test-bot.md](docs/test-bot.md) |
| Save versions | [docs/save-versions.md](docs/save-versions.md) |

## Layout

| Folder | Content |
|---|---|
| `engine/runtime/`, `engine/libs/`, `engine/sdk/` | The LithTech engine, its libraries and its SDK headers |
| `game/shared/` | Game code of the client and the server modules, the save version list |
| `game/client/`, `game/client/base/` | The client module (`libCShell`): the Tron code, and in `base/` the base classes that it builds on |
| `game/server/`, `game/server/base/` | The server module (`libObject`): the Tron code, and in `base/` the base classes that it builds on |
| `game/clientfx/` | The ClientFX module (`libClientFx`) |
| `game/res/` | The string tables of the client and server resource modules (`libCRes`, `libSRes`) |
| `platform/gles/` | The Direct3D 9 subset on OpenGL ES 3 (macOS and WebGL 2) |
| `platform/linux/` | The Linux run scripts (in the Docker image) and the crash tracer |
| `platform/macos/` | The macOS run dir and application bundle |
| `platform/web/` | The browser port: engine glue, CMake toolchain, page and test harness |
| `tools/relay/` | The relay that lets the browser version join a multiplayer game |
| `docker/linux/` | The Linux build image, its dxvk-native patches and the FFmpeg build script |
| `tools/build/` | Build helpers: the git commit of a build, the save version check |
| `tools/test/` | The test bot driver and the animation checks |
| `tests/` | Unit tests of the Linux build (string tables, registry, random numbers) |

## Licences

- **Engine and game code.** The source comes from what the earlier fork called "the apparent GPL
  release of the Jupiter Ex engine before Touchdown Entertainment disappeared": the PC Enterprise
  Edition, build 69, with the game code of Tron 2.0 and No One Lives Forever 2. The repository has no
  licence file for this code. `engine/sdk/Legal.txt` holds the original notices. LithTech is a
  trademark of LithTech, Inc. Tron is a trademark of Disney.
- **FFmpeg.** The startup movies use FFmpeg 9.1 with the Bink decoders only, under the LGPL 2.1 or
  later, built as shared libraries without `--enable-gpl` or `--enable-nonfree`
  (`docker/linux/ffmpeg-bink.sh`). The build downloads the release tarball and checks its hash; the
  repository holds no FFmpeg code. Ship its `COPYING.LGPLv2.1` with the libraries.
- **Other code.** zlib and FreeType 2.0.1 (`engine/libs/zlib`, `engine/runtime/ui/src/freetype-2.0.1`) keep their
  own licences. The submodules nlohmann/json and cppcodec are MIT. The builds download the
  dxvk-native headers (zlib licence), the Khronos headers and ANGLE (BSD) at pinned versions.

## Credits

- **Monolith Productions** made Tron 2.0 and the LithTech engine.
- **James Lacey** put the engine and game sources of the LithTech release on CMake.
- **Rene "Katana Steel" Kjellerup** ported the engine to Linux (the `Katana-Steel/lithtech` fork:
  the JSON registry, the string tables of `engine/libs/DynRes`, the Linux stubs).
- **Rohit Nirmal** made the Direct3D 9 renderer run on dxvk-native.
- **Kyle "MWisBest" Repinski** worked on the NOLF2 data and the engine.
- This repository (`Mheaus/tron-2.0`) continues that fork as a port of Tron 2.0 only. The git history keeps all of
  their work, and the work on the other LithTech games that this repository no longer holds.
