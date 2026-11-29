# Browser build of the engine (phase 1: null renderer)

The engine and the Tron 2.0 game code build with Emscripten. The engine boots in Node and in a
Chromium Worker, with the retail files read-only, and shows the main menu with the null renderer.
Nothing is drawn yet, and there is no sound or input.

Everything runs in Docker. Nothing is installed on the host.

## Build

```sh
web/build.sh            # configure on the first run, then build
web/build.sh clean      # empty the build tree first
```

- Image: `emscripten/emsdk:7.0.1-arm64`. The build tree is in the Docker volume `web-engine-build`
  (`/build`), the Emscripten cache in `web-engine-emcache`, the dependencies in `web-engine-deps`.
- `web/scripts/container-build.sh` builds the dependencies once:
  - mpg123 1.33.7 for wasm (see `web/spikes/mp3-decode`);
  - the Direct3D 9 headers of dxvk-native `native-1.9.2b` (headers only, sha256 checked).
- Debug options (environment variables of `web/build.sh`):
  - `WEB_SAFE_HEAP=ON` links with `-sSAFE_HEAP=2`. It stops on null and out-of-bounds accesses.
  - `WEB_LINE_TABLES=ON` keeps DWARF line tables for `emsymbolizer`.
- Native check: `web/scripts/linux-check.sh` builds the Linux version (DXVK) in the
  `lithtech-tron-build` image, in the volume `web-engine-linux-build`.

Outputs in `/build`:

| File | Role | Size | gzip -9 |
|---|---|---|---|
| `OUT/Lithtech.wasm` | engine, `MAIN_MODULE=2`, CRes compiled in | 2.11 MB | 711 KB |
| `OUT/Lithtech.mjs` | ES module, factory `createLithtech()` | 450 KB | 96 KB |
| `NOLF2/ClientShellDLL/TRON/libCShell.so` | side module | 3.05 MB | 897 KB |
| `NOLF2/ObjectDLL/TRON/libObject.lto` | side module | 4.23 MB | 1.18 MB |
| `NOLF2/ClientFxDLL/libClientFx.fxd` | side module | 252 KB | 69 KB |

The sizes are for the default build (`-O3`, `-sASSERTIONS=2`, function names kept).

## Run

```sh
web/run/boot-node.sh 75        # Node, retail files on NODEFS
web/run/boot-browser.sh 75     # headless Chromium, engine in a module Worker, files on WORKERFS
```

- The retail install is `~/games/tron2` (set `TRON_GAME_DIR` to change it). It is mounted
  read-only and never copied.
- `web/run/rundir.mjs` builds the working directory `/run` in MEMFS, like
  `docker/linux/tron-rundir.sh`: links to the archives under the names that the client opens, the
  side modules, and writable copies of `autoexec.cfg` and `Profiles`.
- The browser run uses the phase 0 image `web-browser-spikes:1.65.1-2`
  (`web/spikes/common/Dockerfile`). `serve.mjs` serves the pages on 127.0.0.1 inside the container,
  with `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`.
  No port is published.
- Playwright gives the page the install folder with `setInputFiles` on an
  `<input webkitdirectory>`. The page sends the `File` objects to the Worker.
- `boot-browser.mjs` writes `web/run/out/browser.log` and checks that:
  - the page is cross-origin isolated;
  - the archives are mounted;
  - the game initialized and the main menu screen is up;
  - the frame loop ran for at least 60 s;
  - nothing aborted.

## How the build is put together

- **Toolchain:** `web/cmake/emscripten-toolchain.cmake` chains Emscripten's toolchain file and
  hooks `lithtech-project.cmake` (flags, pkg-config files) and `main-module.cmake` (export list,
  CRes) into the engine's own CMake files.
- **Render path:** the build uses the D3D9 code path of the engine (`ENABLE_DXVK`, `USE_DXVK`),
  which is the path that runs Tron on Linux. It compiles against the dxvk-native headers and links
  no DXVK library. `ENABLE_NULL_RENDER` links `runtime/render_a/src/sys/nulldib` in place of
  `LIB_D3DRender`:
  - `nullrender.cpp` fills the `RenderStruct`. Surfaces are 32-bit, in memory.
  - `null_d3dlinks.cpp` defines the symbols of `LIB_D3DRender` that the engine uses directly
    (`g_Device`, the shader managers, the render styles, `g_ViewParams` and others).
  - The device is a `NullD3DDevice9` behind the existing `CDirect3DDevice9Wrapper`.
    `gen_null_d3d9.py` generates it from `d3d9.h` at build time. Every method logs once and fails.
    The phase 2 shim replaces this device.
- **Modules:** CShell, Object and ClientFx are side modules, linked with `-Wl,-Bsymbolic`. The
  engine is a `MAIN_MODULE=2`. Its export list (`/build/web/main-exports.json`) holds the symbols that
  the side modules import (`web/scripts/side_imports.py`). Emscripten links side modules with
  `--whole-archive`, so they also get `--allow-multiple-definition`: a static library on the link
  line twice gives two copies of the same member.
- **CRes** is a static library linked whole into the engine. The engine hands CShell its own handle
  (`dlopen(NULL)`), and `dlsym(handle, "LoadString")` finds the string table.
- **Main loop:** `RunFrame()` in `runtime/kernel/src/sys/linux/client.cpp` is one loop iteration. In the
  browser build, `emscripten_set_main_loop` calls it once per animation frame, and the engine frame
  limiter is off.
- **No SDL video:** the engine starts SDL with the timer and events only, and creates no window.
- **Not built for the web:** WONAPI and ServerDir (a stub factory returns NULL and logs once), and
  the tests.

## Stubs

Each one logs once:

- `nullrender: <function> does nothing in the null renderer`;
- `nullrender: IDirect3DDevice9::<method> does nothing`;
- `web stub: Factory_Create_IServerDirectory_Titan returns NULL`.

Sound uses Emscripten's OpenAL. In Node and in a Worker, it gives no audio context, so
`Open3DListener` returns NULL and the sound manager stops. The log says
`sound: the 3D listener did not open, no sound`, then
`sound: no sound buffer, the sound manager is not initialized`. The music segments are skipped.

## Known limits

- The `.rez` reads go through `FileReaderSync`. The boot does about 425,000 reads, so
  `engine-worker.mjs` puts a 64 MB block cache (256 KB blocks) in front of WORKERFS. Without it,
  Chromium had not reached the menu after 88 s.
- C++ exceptions are off (Emscripten default). A `throw` aborts. The only `catch` sites are in
  `libs/RegMgr/linregmgr.cpp` (JSON) and `libs/stdlith/lithexception.h`.
- `dlclose` does nothing in Emscripten, so the per-session reload of Object does not reset it yet.
  Phase 1 does not start a game session.
