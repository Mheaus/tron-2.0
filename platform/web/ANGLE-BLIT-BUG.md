# Chrome / ANGLE Metal: a blit to the default framebuffer loses the previous blit into its source

Status: **not filed.** The owner decides whether to file it. Below is the text for the Chromium issue tracker,
component `Internals>GPU>ANGLE`.

## Effect on the game

The GL shim's `StretchRect` was a `glBlitFramebuffer` into the back buffer (a texture in a framebuffer), and
`Present` blits the back buffer to the canvas. On Chrome with ANGLE Metal the startup movies showed black. So
on WebGL, `StretchRect` draws a full-screen triangle instead (`73158ef8`). `LT_GL_BLIT=1` (page query
`env=LT_GL_BLIT=1`) puts the blit back, to test a Chrome fix:

```sh
PAGE_QUERY='env=LT_GL_BLIT=1' platform/web/run/boot-host.sh 40 movies   # the movie shots are black while the bug exists
```

## Repro

- Page: `platform/web/run/blit-probe/` (no game data). Runner: `platform/web/run/blit-probe-host.mjs`, which starts the installed
  Chrome in the background with its own profile. It prints, per variant, the pixel that `readPixels` returns
  from the canvas, and the colour of an element screenshot:
  ```sh
  PLAYWRIGHT_DIR=<folder above node_modules/playwright>/ node platform/web/run/blit-probe-host.mjs
  ```
- The page can also be opened by hand from any static server: each canvas must be red.

Result on 2026-12-03 (`/tmp/web-p9-results/blit-probe.txt`):

| Variant | Read back | Shown |
|---|---|---|
| main thread, scaled, LINEAR | 0,0,0 | black |
| main thread, `readPixels` of the back buffer between the blits | 255,0,0 | red |
| main thread, no `clear` before the first blit | 0,0,0 | black |
| main thread, second blit into another texture, not the canvas | 255,0,0 (read from that texture) | – |
| worker `OffscreenCanvas`, scaled, LINEAR | 0,0,0 | black |
| worker, scaled, NEAREST | 0,0,0 | black |
| worker, same size | 0,0,0 | black |
| worker, `flush` between the blits | 0,0,0 | black |
| worker, `readPixels` between the blits | 255,0,0 | red |

Not tested: Chrome with `--use-angle=gl` (the page did not finish in 30 s), Safari, Firefox, other GPUs.

## Text of the report

**Title:** WebGL2: blitFramebuffer to the default framebuffer ignores a preceding blitFramebuffer into its
read framebuffer (ANGLE Metal)

**Chrome version:** 158.0.8127.91 (Official Build), macOS 27.2.1 (26B131)

**GPU:** ANGLE (Apple, ANGLE Metal Renderer: Apple M5 Pro, Version 27.2.1 (Build 26B131))

**Steps to reproduce:**

1. Create a WebGL 2 context (`alpha: false, depth: false, stencil: false, antialias: false`).
2. Create two `RGBA8` textures with `texStorage2D`, each attached to its own framebuffer: `src` (64x48,
   filled red with `texSubImage2D`) and `back` (the size of the drawing buffer).
3. Each frame:
   ```js
   gl.bindFramebuffer(gl.FRAMEBUFFER, back.fbo);
   gl.clearColor(0, 0, 0, 1);
   gl.clear(gl.COLOR_BUFFER_BIT);
   gl.bindFramebuffer(gl.READ_FRAMEBUFFER, src.fbo);
   gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, back.fbo);
   gl.blitFramebuffer(0, 0, 64, 48, 0, 0, back.w, back.h, gl.COLOR_BUFFER_BIT, gl.LINEAR);
   gl.bindFramebuffer(gl.READ_FRAMEBUFFER, back.fbo);
   gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, null);
   gl.blitFramebuffer(0, 0, back.w, back.h, 0, back.h, back.w, 0, gl.COLOR_BUFFER_BIT, gl.NEAREST);
   gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
   gl.readPixels(2, 2, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
   ```

**Expected:** the canvas is red, and `px` is 255,0,0,255.

**Actual:** the canvas is black, and `px` is 0,0,0,255. `getError()` is `NO_ERROR`.

- The same happens in a Worker with an `OffscreenCanvas`, with `NEAREST`, with a same-size first blit, and without
  the `clear`.
- `gl.flush()` between the two blits does not help.
- A `readPixels` from `back` between the two blits makes it work.
- If the second blit goes into a third texture instead of the default framebuffer, that texture is red.
- Drawing a textured triangle into `back` instead of the first blit works (seen in our application, not in the page).

So the blit to the default framebuffer seems to read `back` without the pending write of the first blit.

Attached: a page with the variants (the content of `platform/web/run/blit-probe/`).
