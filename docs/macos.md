# Native macOS build of Tron 2.0 (Apple Silicon)

The macOS build runs the engine, the Tron client and the server modules as native arm64 code.
SDL2 gives the window, the input and the OpenGL ES context. OpenAL gives the sound.
The Direct3D 9 renderer draws through an in-tree Direct3D 9 subset on OpenGL ES 3.0
(`platform/gles`). ANGLE translates GL ES to Metal.
The same subset is meant to run on WebGL 2 later, so it uses the WebGL 2 subset of GL ES 3.0 only.

## Requirements

- Xcode command line tools (clang and the macOS SDK).
- CMake, Ninja, pkg-config, SDL2, OpenAL Soft and mpg123, for example with nanobrew:

  ```sh
  nb install cmake ninja pkg-config sdl2 openal-soft mpg123
  ```

- Node.js: the build generates the Direct3D 9 base classes of the subset from `d3d9.h`, and the string table of `CRes`.
- The retail Tron 2.0 data, for example in `~/games/tron2`. The build never copies it.

The first CMake run downloads pinned files and checks their SHA-256 (`cmake/macos-deps.cmake`):

- the Direct3D 9 headers of dxvk-native `native-1.9.2b` (headers only);
- the Khronos GL ES 3 and KHR headers, at fixed commits;
- ANGLE (`libEGL.dylib`, `libGLESv2.dylib`) from the Electron v43.8.12 darwin-arm64 release.
  CMake copies both files to `build-macos/OUT`, next to `Lithtech`.
- the FFmpeg 9.1 source (`ffmpeg.org`), for the startup movies. CMake builds it once with
  `docker/linux/ffmpeg-bink.sh` (a few minutes) into `build-macos/_deps/ffmpeg-bink`, and copies
  `libavformat`, `libavcodec` and `libavutil` to `build-macos/OUT`. FFmpeg keeps its configure line in the
  libraries, so the build uses the neutral `--prefix=/opt/ffmpeg-bink` and installs with a `DESTDIR`. A build folder
  from before this change builds FFmpeg again once. See [Startup movies](#startup-movies).

## Build

From the repository root:

```sh
cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build-macos
```

The build logs its git commit at start and writes it next to each save. To add a save version,
append one line to `game/shared/TronSaveVersionList.h`. Read `docs/save-versions.md`.

### Move a build dir to the layout of 2026-12-04

On 2026-12-04 the code moved from `NOLF2/`, `runtime/`, `libs/`, `sdk/` and `web/` to `engine/`, `game/` and
`platform/`. A build dir made before the move keeps its cache, its downloads and its run dir. Run these commands from
the repository root:

```sh
cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build-macos
platform/macos/tron-rundir.sh build-macos ~/games/tron2 build-macos/rundir
platform/macos/tron-app.sh build-macos ~/games/tron2 build-macos/rundir   # only if you use Tron.app
rm -rf build-macos/NOLF2 build-macos/runtime build-macos/libs
```

- CMake uses the old cache. The downloads in `build-macos/_deps` and the FFmpeg build stay.
- The modules are now in `build-macos/game/`. **The old modules stay on disk**, and the links of the run dir
  still point to them: without `tron-rundir.sh`, the game starts the old build with no error. `tron-rundir.sh`
  changes only the links. The saves, `autoexec.cfg`, `display.cfg` and `Profiles` stay.
- The last line removes the old modules, so a forgotten link fails at start and does not run old code.
- To check the links: `ls -l build-macos/rundir build-macos/rundir/Game | grep -- '->'`. Each module link must
  point into `build-macos/game/`.

## Run

Link the build and the retail data into a run dir. The script makes links and copies the
configuration files only:

```sh
platform/macos/tron-rundir.sh build-macos ~/games/tron2 build-macos/rundir
cd build-macos/rundir
./Lithtech -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez
```

To start a level directly, add `+runworld worlds/retailsingleplayer/m01-01`.

At start, the game window comes to the front. Set `LT_NO_RAISE=1` to keep it behind the other
windows, for example in test runs that must not take the focus.

The run dir links the retail `Movies` folder for the startup movies. A run dir made before this
link plays no movie: run `tron-rundir.sh` again.

### Application bundle

To start the game from the Finder or the Dock, make a `Tron.app` after the run dir:

```sh
platform/macos/tron-app.sh build-macos ~/games/tron2 build-macos/rundir
open build-macos/Tron.app
```

The bundle holds links to the build, a launcher that starts the game in the run dir, and an icon
that the script makes from the retail data with `sips` and `iconutil`. The 16 and 32 pixel sizes use
the 32x32 icon of `Tron.exe`. The larger sizes use the disc of the help image `HelpImg_Disc.dtx`
in `Game.rez` (`platform/macos/rez-dtx.mjs`).
Nothing of the retail data goes into the repository. Make the bundle again if you move the run dir.
Arguments after `open build-macos/Tron.app --args` go to the game.

### Retina displays

The bundle is `NSHighResolutionCapable`. ANGLE makes the drawable in pixels, so on a Retina display
it is twice the window size. The window size in points is the resolution of the display menu, and
the engine keeps all its sizes in points. The shim gives the back buffer and its depth buffer the
pixel size of the window, and it scales the viewport, the scissor, `Clear`, `ColorFill` and
`StretchRect` to pixels. So the 3D view, the HUD and the menus are sharp to the pixel.

- The shim measures the scale once, from the first back buffer. It uses only an integer scale.
  Another scale logs a line and keeps the size in points.
- `LockRect` on the back buffer reads a copy at the size in points. Its unlock writes back only the
  locked rect, so the rest of the picture stays sharp.
- `LT_GL_NO_HIDPI=1` keeps the back buffer at the size in points.

## Window and fullscreen

The retail display menu has a resolution list and no window option. Retail reads the engine console
variable `Windowed`. The port uses this variable and one more:

| Variable | Values | Default |
|---|---|---|
| `Windowed` | 1 = a window of the resolution size, 0 = fullscreen | 1 |
| `BorderlessFullscreen` | 1 = fullscreen at the desktop resolution, 0 = fullscreen with a change of the display mode | 1 |

- **Command line:** `+windowed 0` starts in fullscreen, `+windowed 1` in a window. `+BorderlessFullscreen 0`
  picks the display mode change. The command line wins over `display.cfg`, and the game saves the value.
- **At run time:** Alt+Enter, or Command+Enter, switches between the window and fullscreen. The game
  saves the choice in `display.cfg`, as it saves the resolution of the display menu.
- **Green button:** the green button of the title bar, Window > Enter Full Screen (Control+Command+F) put
  the game in its own fullscreen Space, as in other Mac apps, and bring it back. `Windowed` follows
  (Space = 0, window = 1), and the game saves it in `display.cfg` and in the profile. The window keeps a
  fixed size: its edges do not resize it, and only the display menu changes the resolution.
- **Resolution:** the display menu works in each mode. In fullscreen, the shim draws the picture at
  the resolution of the menu, scales it with its aspect to the screen, and draws black bars at the sides.
  The mouse positions go through the same scale, so the menus react under the cursor.
- **Borderless fullscreen** (the default) is the macOS fullscreen Space, for the green button and for
  Alt+Enter or Command+Enter. With `SDL_VIDEO_MAC_FULLSCREEN_SPACES=0` in the environment, it covers the
  screen in the current Space with no animation, and the green button only zooms the window.
- **Internals:** SDL2 gives the fullscreen button only to resizable windows. The game window is not
  resizable, so `lt_SyncWindowMode` (`render.cpp`, `sys/macos/nswindow.cpp`) sets
  `NSWindowCollectionBehaviorFullScreenPrimary` on the NSWindow at start and after each window event.
  When the NSWindow enters or leaves a Space that SDL did not ask for, it calls `SDL_SetWindowFullscreen`:
  SDL finds the window already in that state, records it, and the window does not move again. At start,
  the log has `Window button: collectionBehavior 0x80 (fullscreen primary), ... zoom button enabled`.
- **Display mode change** (`BorderlessFullscreen 0`) uses the display mode nearest to the resolution
  and logs it, for example "the display has no 1024x768 mode. It uses 1280x800". The bars stay.
- **Retina:** the shim measures the scale on the window, before the fullscreen change, because macOS
  changes the window size later. The picture stays sharp in each mode.
- If macOS refuses the fullscreen change, the game logs it, stays in a window and tries again for
  about 2 seconds.
- The mouse is captured in play (relative mode) in each mode. In the menus, the cursor is free.
- `LT_GL_DUMP_WINDOW=<file.ppm>` writes the picture that the window shows, bars included.

## Speed up the game for play tests

`TimeScale` runs the whole game faster. It is off (1) by default, and the game does not save it.

```sh
./Lithtech -rez GameDLL.rez ... +TimeScale 4 +runworld worlds/retailsingleplayer/m01-01
LT_TIMESCALE=2 ./Lithtech -rez GameDLL.rez ...
```

`LT_TIMESCALE` sets the start value. `+TimeScale` on the command line comes after it and wins. The engine
limits the scale to 16.

The scale applies to:

- the server: AI, scripts and their delays, physics, projectiles, keyframers, the game time;
- the client: model and sprite animations, particles, ClientFX, the player movement and its
  prediction, the camera, the HUD timers and the subtitles, the head and aim tracking;
- the sounds: they play at a pitch equal to the scale and end in game time, so that a cutscene that
  waits for a voice line also runs faster. The voices sound high.

Above 1, the server splits each frame into several steps. Each step is not longer than a step at
scale 1 with the same frame rate (or 60 Hz, if the frame is shorter). The 0.2 s limit on the real
frame time stays. The client takes one step per frame. The game limits the player step to 0.1 s, so
the player movement keeps the scale only if a frame takes less than 0.1 s divided by the scale
(25 ms at x4).

With a scale other than 1, `LT_DEBUG_FPS` also prints the game time that the client and the server
counted per second of real time: `timescale=4.00 client_x=4.00 server_x=3.97`. `server_x` changes from
one line to the next, but its mean stays at the scale.

A save made at x4 loads at x1. The menus, the loading screen and the interface ClientFX use the real
time. The network timeouts too.

## Debug traces

| Variable | Effect |
|---|---|
| `LT_DEBUG_GL=1` | Logs each GL error with the name of the operation, and each new generated program. |
| `LT_DEBUG_GL_FRAME=<n>` | Logs each draw of frame `n`: vertex format, states, texture stages. |
| `LT_DEBUG_GL_TRIGGER=<file>` | Logs each draw of the next frame after you create the file (`touch <file>`). The game deletes the file. |
| `LT_DEBUG_GL_SOLID=1` | Draws all transformed geometry in magenta, to separate geometry problems from texture problems. |
| `LT_GL_DUMP=<file.ppm>` | Writes the back buffer to the file every `LT_GL_DUMP_EVERY` frames (default 60). |
| `LT_GL_DUMP_WINDOW=<file.ppm>` | Writes the picture of the window (bars included) to the file every `LT_GL_DUMP_EVERY` frames. |
| `LT_DEBUG_GL_HITCH=<ms>` | Logs each frame longer than `ms`, with the programs built and the texture uploads of that frame, and their time. |
| `LT_GL_PROGRAM_LIST=<file>` | Sets the program list file (see below). `0` turns the list off. |
| `LT_DEBUG_FPS=<seconds>` | Logs the frame rate (engine trace, as on Linux). With `TimeScale`, also the game time per real second. |
| `LT_TIMESCALE=<n>` | Runs the game `n` times faster (see above). |
| `LT_GL_SWAP_INTERVAL=<n>` | Overrides the swap interval of the presentation parameters. ANGLE on Metal still syncs to the display with 0. |
| `LT_GL_NO_PRESENT=1` | Benchmark: `Present` waits for the GPU with `glFinish` and does not swap, so the display sync does not cap the frame rate. The window shows nothing new. |
| `LT_DEBUG_INPUTFILE=<file>` | Reads each line of the file as an input event, then deletes the file: `keydown <SDL key name>` (`_` for a space, for example `Left_Ctrl`), `keyup <name>`, `mousedown 1\|3`, `mouseup 1\|3`, `motion <dx> <dy>`, `moveto <x> <y>` (window position, also used by the next button events), `wheel <dy>` (a mouse wheel event: positive is up), `console <command>` (an engine console command, for example `console ResizeScreen 1280 800`), `text <string>` (text input events with the rest of the line, as typed characters: edit boxes take them). A key line keeps the modifier keys of the file, so `keydown Left_Option` then `keydown Return` is Alt+Enter. On macOS, SDL names Alt `Left Option`. Tests use it to play a game window that does not have the focus. The game renames the file before it reads it, so a line written during the read stays for the next frame. A key name gives the key of the current keyboard layout: on AZERTY, `q` presses the key in the A position. `keydown #<SDL scancode>` presses a physical key, for example `#52` for the key right of `;` (`ù` on AZERTY). |
| `LT_TESTBOT=<file>` | Turns on the test bot. It reads commands from the file (see [test-bot.md](test-bot.md)). |
| `LT_DEBUG_DISC=1` | Logs `LTDISC thrown`, `recall sent` and `returned` with the game time. |
| `LT_DEBUG_DAMAGEFX=1` | Logs `LT_DEBUG_DAMAGEFX <game time> start\|stop <DamageFX>` for each screen damage effect of the player, and `nofx <ClientFX>` when its effect is not in the FX data. |
| `ANGLE_DEFAULT_PLATFORM` | The game sets `metal` if the variable is empty. Set `gl` to try the ANGLE OpenGL back end. |

## Startup movies

At start, the game plays the three retail logo movies in order: `Movies\DisnLogo.bik`,
`Movies\lithLogo.bik` and `Movies\nvidia.bik` (Bink 1, 640x480, about 27 s together), then
the main menu shows. One key or one left or right mouse click skips the current movie.
`+DisableMovies 1` turns them off. `+runworld` and `+skiptitle 1` do not play them.

The decoder is FFmpeg 9.1 (LGPL 2.1 or later), built with the Bink demuxer and the Bink video
and audio decoders only, and no GPL part (`docker/linux/ffmpeg-bink.sh`). The engine links the
three shared libraries. `Lithtech` finds them next to itself through its `@executable_path`
rpath. The rpath list also has `/opt/homebrew/lib`, where Homebrew can have an FFmpeg of the same
version with GPL parts, so keep the three files in `build-macos/OUT`.

- The picture goes to a Direct3D 9 render target texture, and `StretchRect` scales it to the
  screen with the aspect ratio of the movie. A blit needs no shader. A fixed-function quad needs a
  new program, and at start that program waits behind the program warm-up for about 20 s.
- The sound goes to the OpenAL context of the sound driver. The played sound sets the movie
  clock. Without sound, the clock follows the real time but stops during a game frame longer
  than 0.25 s.
- If a movie file is missing, the game logs `Video: <name> not found` and goes to the main menu,
  as retail does when a movie does not start.
- The log has one line when each movie starts, stops (skip) or ends, with the frames, the sound
  and the play time.

## Program warm-up

ANGLE on Metal builds each generated fixed-function program in about 1 ms when the Metal shader
cache has it, and in 30 to 50 ms when it does not. A new program at the first draw that needs it
makes the frame wait. The first seconds of the intro cutscene need about 80 programs.

The shim writes the key of each new program to `~/Library/Application Support/LithTech/d3dgl/programs.bin`.
At the next start, the device starts the build of all the programs of the list, with
`GL_KHR_parallel_shader_compile`, and does not wait for them. A draw waits only if its program
is still in the build. The game logs `program warm-up: <n> programs started`.

- The list grows with each program that a game session needs for the first time.
- A list with another format (header or key size) is replaced by a new list. The game logs it.
- The first start without a list builds each program at its first draw, as before.
- A program with a pixel shader is not in the list: the shader exists only after the engine creates it.
- A new key format (this version adds the pixel shader to the key) replaces the old list once.

The subset always logs, once each, the Direct3D methods, states and formats that it does not
support (lines that start with `d3dgl: unsupported`). It does not hide a missing feature.

## What the Direct3D 9 subset supports

- Device: creation on the SDL window, `Reset`, `Clear`, `Present`, viewport, scissor, all render
  states stored and read back, Direct3D default states.
- Render targets: an off-screen back buffer in Direct3D row order (flipped once in `Present`),
  render target textures, depth-stencil surfaces, `StretchRect`, `ColorFill`, read back with `LockRect`.
- Multisampling: `MultiSampleType` 2, 4 or 8 (powers of two up to the GPU limit, as DXVK; ANGLE on
  Metal has 4). Draws to the back buffer go to multisampled render buffers. Each read of the back
  buffer (`Present`, `LockRect`, `StretchRect`) resolves them first. The game turns it on with the
  console variable `AntiAliasFSOverSample` (for example `+AntiAliasFSOverSample 4`); no menu sets it.
  Render target textures keep one sample.
- Textures: 2D and cube, all mip levels, DXT1/3/5 through the S3TC extensions,
  A8R8G8B8, X8R8G8B8, R5G6B5, A1R5G5B5, X1R5G5B5, A4R4G4B4, A8, L8, A8L8 (converted on the CPU),
  and the bump formats V8U8, Q8W8V8U8 and X8L8V8U8 (signed U and V, unsigned L, as DXVK).
- Filters: point, linear, anisotropic (`EXT_texture_filter_anisotropic`, up to 16 samples, only
  with an anisotropic min or mag filter, as DXVK).
- Buffers: vertex and index buffers with a CPU copy, uploaded on `Unlock`; 16-bit and 32-bit indices.
- Draws: `DrawPrimitive`, `DrawIndexedPrimitive` (the base vertex moves the attribute offsets),
  `DrawPrimitiveUP`, `DrawIndexedPrimitiveUP`, all six primitive types.
- Fixed-function pipeline, generated as GLSL from a hashed state key:
  `XYZRHW` and transformed vertices, the Direct3D half-pixel offset, vertex blending with up to
  4 matrices, lighting (directional, point, spot, material sources), texture coordinate
  generation (camera-space normal, position, reflection vector, sphere map), texture transforms and
  projection, 8 texture stages with all texture ops except `PREMODULATE` (the bump env-map ops offset
  the coordinates of the next stage, as DXVK), `TEMP` result, mip LOD bias, alpha test, vertex and
  table fog, specular add.
- Pixel shaders 1.0 to 1.3, translated from the byte code to GLSL: `tex`, `texcoord`, `texkill`,
  the arithmetic instructions, `def`, coissue, modifiers. The vertex part stays fixed-function, and
  fog and alpha test apply after the shader. Retail Tron has one shader in use, `ps\screenglow.ps`
  (the blur of the screen glow). Another version fails `CreatePixelShader` with a log line, so the
  engine takes its fallback.
- Gamma ramp (the brightness slider): `Present` draws the back buffer through a 256-entry lookup
  texture. With the identity ramp (gamma 1.0), `Present` does a plain blit and the pass costs nothing.
  The shader always normalizes normals, so `D3DRS_NORMALIZENORMALS` has no effect.
- Wireframe: GL ES has no polygon mode, so the edges of the triangles are drawn as lines. The edges of
  culled triangles are visible too.

Not supported (logged): vertex shaders, pixel shaders 1.4 and later, vertex declarations, streams
other than 0, `PREMODULATE`, user clip planes, point sprites, indexed vertex blending,
two-sided stencil, border and mirror-once addressing, automatic mipmaps, sRGB, multisampled render
target textures, queries other than events.
The device caps report these features as missing, so the engine takes its own fallbacks.
The retail data has no vertex shader in use: the `.vsh` files of the render styles are in `Game.rez`,
but the game code never registers them, on any platform.

The caps follow DXVK, so the engine takes the same paths on the Mac as on Linux:

- `VertexTextureFilterCaps` has no anisotropic filter. The engine tests this field before it sets an
  anisotropic filter, so the option "Anisotropic" of the Performance screen filters linear on both.
- The PolyGrid water uses the cube environment map and the Fresnel alpha, as on Linux. Its bump path
  needs `ps\envbumpmap.ps`, which no retail rez has, so no platform draws it.
- The option "Environment bump mapping" writes `envbumpmapenable`, which the engine does not read.
  No retail texture has an `EnvBumpMap` command.

The retail profile turns the glow off: set `ScreenGlowEnable = 1` in `Profiles/Player.txt` of the run
dir, or use the performance menu.

`build-macos/OUT/d3dgl_pixel_test` checks the pixel shaders, the bump env-map stages, the sphere map,
anisotropy and multisampling: it draws known textures in a hidden window, reads the back buffer and
prints one PASS or FAIL line for each check.
