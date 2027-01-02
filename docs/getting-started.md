# Getting started

This guide tells you how to play Tron 2.0 with this port on macOS, Linux or in a browser.
The port has no game data. It runs with the files of your own copy of the game.

1. [Get the game files](#1-get-the-game-files)
2. Play from a release: [macOS](#macos-release), [Linux](#linux-release), [browser](#browser-release)
3. Or build from source: [macOS](#macos-from-source), [Linux](#linux-from-source), [browser](#browser-from-source)
4. [Saves and settings](#saves-and-settings), [updates](#update), [troubleshooting](#troubleshooting)

## 1. Get the game files

You need Tron 2.0 for Windows (PC), updated to version **1.042**. The port was tested with the 1.042
update. Install the game on a Windows PC, or with Wine, then apply the 1.042 patch.

Here's the link to the game's steam page : https://store.steampowered.com/app/327740/TRON_20

Copy these files from the installation folder to one folder on your computer, for example `~/games/tron2`:

| File | Note |
|---|---|
| `Engine.REZ`, `Game.rez`, `Game2.rez`, `Sound.rez` | the game data |
| `GameDLL.rez`, `Gamep3.rez`, `Gamep4.rez`, `gamep5.rez`, `gamep6.rez` | the 1.042 update. Without them, the game does not start. |
| `autoexec.cfg` | the default settings |
| `Profiles` (folder) | the default player profile |
| `Movies` (folder) | optional: the logo movies at start |

The case of the names does not matter. The port only reads this folder: it never changes it.

The menu shows `v1.042` at the top when the game runs.

## 2. Play from a release

Download the archive for your system from the
[releases page](https://github.com/Mheaus/tron-2.0/releases). `SHA256SUMS` has the checksum of each file:

```sh
shasum -a 256 -c SHA256SUMS --ignore-missing   # macOS
sha256sum -c SHA256SUMS --ignore-missing        # Linux
```

### macOS release

`tron2-<version>-macos-arm64.zip` holds `Tron.app`, for Apple Silicon Macs with macOS 15 or later.

1. Unzip the archive. Move `Tron.app` from the folder `tron2-<version>-macos-arm64` to `Applications`.
2. The app is not signed by Apple, so macOS stops it at the first start ("Apple could not verify…").
   Remove the quarantine mark once, in Terminal:

   ```sh
   xattr -dr com.apple.quarantine /Applications/Tron.app
   ```

   Or, without Terminal: open `Tron.app` once, click **Done**, then open **System Settings →
   Privacy & Security** and click **Open Anyway** next to the message about `Tron`. (Since macOS 15, a
   right-click → Open does not do this step.)
3. Open `Tron.app`. It asks for the folder of your game files once and keeps the answer.

To give the folder from Terminal, or to pick another folder later:

```sh
/Applications/Tron.app/Contents/MacOS/Tron --game-dir ~/games/tron2
```

Other game arguments follow the folder, for example `+runworld worlds/retailsingleplayer/m01-01`
to start the first level.

### Linux AppImage (most distributions)

`tron2-<version>-linux-x86_64.AppImage` and `tron2-<version>-linux-arm64.AppImage` are one file each. They hold
the game and its libraries (SDL2, OpenAL Soft, mpg123, FFmpeg, dxvk-native), built on Ubuntu 22.04. They need
**glibc 2.35** and the C++ library of GCC 12 (`GLIBCXX_3.4.30`) or later: Ubuntu 22.04, Debian 12, Fedora 36 and
later. They also need a Vulkan driver and the libraries that every desktop has: X11 or Wayland, ALSA, libdrm,
libgbm, libgpg-error.

1. Make the file executable and start it:

   ```sh
   chmod +x tron2-v0.3.4-linux-x86_64.AppImage
   ./tron2-v0.3.4-linux-x86_64.AppImage
   ```

2. At the first start, it asks for the folder of your game files: a folder dialog (with `zenity` or
   `kdialog`), else a question in the terminal. You can also give the folder:
   `./tron2-v0.3.4-linux-x86_64.AppImage --game-dir ~/games/tron2`.

The AppImage keeps the folder, the saves and the settings in `~/.local/share/tron2`, as the archive does.

- The AppImage mounts itself with FUSE: it holds its own FUSE library, but it needs the `fusermount3` or
  `fusermount` program (package `fuse3`, on most desktops already). Without FUSE (some containers), add
  `--appimage-extract-and-run`: it unpacks the AppImage in `/tmp` and starts it from there.
- With an NVIDIA GPU, install the NVIDIA driver; otherwise `mesa-vulkan-drivers` (Debian, Ubuntu, Fedora).
- A desktop has the libraries already. On a minimal system, these packages are enough (a GPU driver from the
  distribution or the GPU maker can replace the Mesa Vulkan driver):

  | Distribution | Packages |
  |---|---|
  | Debian 12, Ubuntu 22.04 and later | `libvulkan1 mesa-vulkan-drivers libgpg-error0 libgbm1 libwayland-client0 libx11-6 libx11-xcb1 libasound2` (`libasound2t64` on Debian 13, Ubuntu 24.04) |
  | Fedora | `vulkan-loader mesa-vulkan-drivers libgpg-error mesa-libgbm libwayland-client libX11 libX11-xcb alsa-lib` |
  | Arch Linux (x86_64) | `vulkan-icd-loader libgpg-error mesa wayland libx11 alsa-lib` and the Vulkan driver of the GPU: `vulkan-radeon`, `vulkan-intel`, `nvidia-utils`, or `vulkan-swrast` (software) |

### Linux release

`tron2-<version>-linux-x86_64.tar.gz` and `tron2-<version>-linux-arm64.tar.gz` need glibc 2.38 and the
C++ library of GCC 13.2 or later (Debian 13, Ubuntu 24.04, Fedora 39 and later), and a Vulkan driver.

1. Install the libraries. On Debian 13 (trixie) and Ubuntu 24.04 or later:

   ```sh
   sudo apt install libsdl2-2.0-0 libopenal1 libmpg123-0t64 libvulkan1 mesa-vulkan-drivers
   ```

   With an NVIDIA GPU, use the NVIDIA driver in place of `mesa-vulkan-drivers`.
   On other distributions, install SDL2, OpenAL Soft, mpg123 and a Vulkan loader and driver.
2. Unpack the archive and start the game with the folder of your game files:

   ```sh
   tar -xzf tron2-v0.1.0-linux-x86_64.tar.gz
   cd tron2-v0.1.0-linux-x86_64
   ./tron2 --game-dir ~/games/tron2
   ```

The launcher keeps the folder. The next time, start it with `./tron2`. Without `--game-dir`, the first start
asks for the folder (a folder dialog, or a question in the terminal).

### Browser release

`tron2-<version>-web.zip` runs in Chrome, Firefox or Safari, on a computer with a recent GPU.
It needs [Node.js](https://nodejs.org) 20 or later for a small local server.
The game files stay on your computer.

1. Unzip the archive and start the server:

   ```sh
   unzip tron2-v0.3.4-web.zip
   cd tron2-v0.3.4-web
   node serve.mjs
   ```

2. Open <http://127.0.0.1:8080/index.html>. Keep that address: the browser keeps the game files and
   the saves for one address only.
3. Click **Choose the Tron 2.0 folder** and pick the folder of your game files.
   The page copies them into the storage of the browser (about 2.5 GB), then starts the game.
   The next time, click **Play**.

`node serve.mjs 9000` uses another port. Stop the server with Ctrl+C.

To put the page on a web server, use the image of `docker/web-host` behind a proxy that gives https. Without https, the
browser refuses the page. The server holds only the port: each player picks their own game files. For multiplayer, the
player starts the relay on their own computer with `--origin https://<your host>`.

## 3. Build from source

Clone the repository with its submodules:

```sh
git clone --recurse-submodules https://github.com/Mheaus/tron-2.0.git
cd tron-2.0
```

### macOS from source

You need an Apple Silicon Mac, the Xcode command line tools, [Homebrew](https://brew.sh) and Node.js.

```sh
xcode-select --install          # if clang is not installed yet
brew install cmake ninja pkg-config sdl2 openal-soft mpg123 node
export PKG_CONFIG_PATH="$(brew --prefix openal-soft)/lib/pkgconfig"   # Homebrew does not link openal-soft
cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build-macos
```

The first `cmake` downloads ANGLE, headers and the FFmpeg source, then builds FFmpeg (a few minutes).
Then link the build and your game files into a run dir, and start the game:

```sh
platform/macos/tron-rundir.sh build-macos ~/games/tron2 build-macos/rundir
cd build-macos/rundir
./Lithtech -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez
```

`platform/macos/tron-app.sh build-macos ~/games/tron2 build-macos/rundir` makes a `Tron.app` that starts
this run dir. [macos.md](macos.md) has the options.

### Linux from source

The build runs in a Docker image, on Linux or on a Mac with Docker. Use `arm64` on an arm64 host
and `amd64` on an x86_64 host.

```sh
docker build --platform linux/arm64 -t lithtech-tron-build:arm64 docker/linux
docker run --rm --platform linux/arm64 -e LT_GIT_COMMIT="$(tools/build/git-commit.sh)" -v "$PWD":/src -w /src \
  lithtech-tron-build:arm64 bash -c 'cmake -S . -B build-tron-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build-tron-arm64'
```

For x86_64: `--platform linux/amd64`, the image name `lithtech-tron-build` and the build dir `build-tron`.

You have two ways to play this build:

- **In the container**, with the picture in a browser tab (noVNC, software rendering):

  ```sh
  docker run --rm --platform linux/arm64 -v "$PWD":/src -v "$HOME/games/tron2":/game:ro \
    lithtech-tron-build:arm64 /src/platform/linux/tron-rundir.sh
  platform/linux/tron-play.sh start
  ```

  Open <http://localhost:6080/vnc.html>. `platform/linux/tron-play.sh stop` stops the game.
  [linux.md](linux.md) has the details.
- **On the Linux desktop**, with your GPU: collect the build and its libraries into a folder, add the
  launcher, then start it as in [Linux release](#linux-release). Install the packages of that section first.

  ```sh
  docker run --rm --platform linux/arm64 --user "$(id -u):$(id -g)" -v "$PWD":/src -w /src \
    lithtech-tron-build:arm64 tools/release/linux-collect.sh build-tron-arm64 dist/tron2-linux
  cp tools/release/linux-launcher.sh dist/tron2-linux/tron2
  cp tools/release/retail-files.sh dist/tron2-linux/share/
  dist/tron2-linux/tron2 --game-dir ~/games/tron2
  ```

  On x86_64, use `--platform linux/amd64`, `lithtech-tron-build` and `build-tron`.

### Browser from source

The build runs in Docker. The server needs Node.js.

```sh
platform/web/build.sh
platform/web/run/serve-host.sh 8080
```

Open <http://127.0.0.1:8080/index.html> and pick the folder of your game files, as in
[Browser release](#browser-release). [browser.md](browser.md) has the build options and the limits.

## Saves and settings

| Version | Folder |
|---|---|
| macOS release | `~/Library/Application Support/Tron2` |
| Linux release and AppImage | `~/.local/share/tron2` (or `$XDG_DATA_HOME/tron2`) |
| From source | the run dir, for example `build-macos/rundir` |
| Browser | the storage of the browser, for the address of the page |

In the browser, **Export saves** writes the saves, the profiles and the settings to a zip file, also during a game.
**Import saves**, on the start screen, puts an export back and replaces the present ones. It also takes a zip of the
`Save` folder of the macOS or Linux version. **Protect the storage** asks the
browser to keep the saves and the game files when the disk is short of space; the browser can refuse. In Chrome and Edge,
**Save to a folder** also writes each change to the subfolder `Tron 2.0 browser saves` of a folder that you choose. If
another browser wrote that folder, the page asks which saves you keep. To use saves of
the browser in the macOS or Linux version, unzip an export and copy its `Save` folder into the folder of the table above.

The saves are in `Save/`, the player profile and the key bindings in `Profiles/`, the screen settings in
`display.cfg`. `game-dir.txt` holds the folder of your game files. The other files of the folder are
links that the launcher makes again at each start.

`TRON_DATA_DIR=<folder>` makes the macOS and Linux launchers use another folder.

## Update

- **Release:** replace `Tron.app` or the unpacked folder with the new one. The saves and settings stay in
  their folder. On macOS, remove the quarantine mark of the new `Tron.app` again.
- **Browser release:** unpack the new archive and start its server on the same port. The browser keeps the
  game files and the saves.
- **From source:** `git pull --recurse-submodules`, then the same `ninja` or `docker run` build command.
  The run dir only holds links, so it uses the new build.

## Troubleshooting

**"the folder … does not hold these Tron 2.0 files: …"**
The folder misses the files of the list. Check the folder against [the table](#1-get-the-game-files).
The `Gamep*.rez` files come from the 1.042 update.

**"no Tron 2.0 folder yet"**
Start once with `--game-dir <folder>`. The Linux launcher asks for the folder only with a folder dialog
(`zenity` or `kdialog`) or in a terminal.

**AppImage: "error while loading shared libraries: lib….so"**
The system lacks a library that the AppImage takes from the host. Install it with the package manager; the list
is in [Linux AppImage](#linux-appimage-most-distributions). In a container, also add `--appimage-extract-and-run`.

**macOS: "Tron is damaged" or "Apple could not verify"**
Remove the quarantine mark: see [macOS release](#macos-release).

**macOS: nothing happens when I open the app**
Read `~/Library/Application Support/Tron2/Tron.log`.

**Black screen, or the game stops at start (Linux)**
Check that Vulkan works: `vulkaninfo --summary` (package `vulkan-tools`) must list your GPU.
Install `mesa-vulkan-drivers`, or the Vulkan driver of your GPU.

**A small picture with black bars (Linux, fullscreen)**
dxvk-native does not scale the picture. Pick the screen resolution in Options → Display.

**No sound**
Check the volume in Options → Sound and the output device of your system. On Linux, the game uses
OpenAL: `libopenal1` must be installed. In a browser, click in the page once: the browser starts the
sound only after a click.

**Browser: "SharedArrayBuffer" or a blank page**
Open the page at `http://127.0.0.1:<port>` or `http://localhost:<port>`, from the server of the archive.
A page opened as a file, or from another server, cannot run the game.

**Browser: the copy fails, or the browser asks for the files again**
The game files need about 2.5 GB of free disk space. The page asks the browser to keep the files. If
the browser refuses, it can remove them when the disk is full: pick the folder again. The saves stay.
**Remove the copied files** on the page frees the space. A new port or address is a new storage: the
browser asks for the files again and shows no saves.

**Movies do not play**
The `Movies` folder is optional. Without it the game starts with no logo movies.

Other problems: open an issue on GitHub with the log. The macOS release writes
`~/Library/Application Support/Tron2/Tron.log`. From a terminal, the game writes its log to the terminal.
In a browser, the page has an **Engine log** under the game.
