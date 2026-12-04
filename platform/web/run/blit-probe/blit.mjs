// The GL sequence of the engine's StretchRect + Present, without game data:
//   1. clear the "back buffer" (a texture in a framebuffer) to black;
//   2. glBlitFramebuffer a red source texture into it (scaled, LINEAR), as StretchRect did;
//   3. optionally read one pixel of the back buffer (the read that hid the bug);
//   4. glBlitFramebuffer the back buffer to the default framebuffer, as Present does.
// Expected: the canvas shows red. Seen on Chrome with ANGLE Metal: see platform/web/ANGLE-BLIT-BUG.md.
export const ATTRIBS = { alpha: false, depth: false, stencil: false, antialias: false, premultipliedAlpha: false, powerPreference: 'high-performance' };

function target(gl, w, h) {
  const tex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, tex);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, w, h);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  const fbo = gl.createFramebuffer();
  gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
  return { tex, fbo, w, h, complete: gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE };
}

export function setup(gl, opts) {
  const src = target(gl, 64, 48);
  const red = new Uint8Array(64 * 48 * 4);
  for (let i = 0; i < red.length; i += 4) { red[i] = 255; red[i + 3] = 255; }
  gl.bindTexture(gl.TEXTURE_2D, src.tex);
  gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 64, 48, gl.RGBA, gl.UNSIGNED_BYTE, red);
  const back = target(gl, gl.drawingBufferWidth, gl.drawingBufferHeight);
  const copy = target(gl, gl.drawingBufferWidth, gl.drawingBufferHeight);
  return { src, back, copy, opts };
}

// Returns the pixel at the centre of the default framebuffer, read after the Present blit.
export function frame(gl, { src, back, copy, opts }) {
  gl.bindFramebuffer(gl.FRAMEBUFFER, back.fbo);
  gl.clearColor(0, 0, 0, 1);
  if (!opts.noClear) gl.clear(gl.COLOR_BUFFER_BIT);
  gl.bindFramebuffer(gl.READ_FRAMEBUFFER, src.fbo);
  gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, back.fbo);
  const sameSize = opts.sameSize;
  gl.blitFramebuffer(0, 0, src.w, src.h, 0, 0, sameSize ? src.w : back.w, sameSize ? src.h : back.h, gl.COLOR_BUFFER_BIT, opts.nearest ? gl.NEAREST : gl.LINEAR);
  const px = new Uint8Array(4);
  if (opts.readBetween) {
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, back.fbo);
    gl.readPixels(1, 1, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
  }
  if (opts.flush) gl.flush();
  gl.bindFramebuffer(gl.READ_FRAMEBUFFER, back.fbo);
  gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, opts.toTexture ? copy.fbo : null);
  gl.blitFramebuffer(0, 0, back.w, back.h, 0, back.h, back.w, 0, gl.COLOR_BUFFER_BIT, gl.NEAREST);
  gl.bindFramebuffer(gl.READ_FRAMEBUFFER, opts.toTexture ? copy.fbo : null);
  gl.readPixels(2, 2, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
  return [...px];
}
