import { ATTRIBS, setup, frame } from './blit.mjs';
onmessage = ({ data: { canvas, opts, frames } }) => {
  const gl = canvas.getContext('webgl2', ATTRIBS);
  const st = setup(gl, opts);
  let n = 0, px;
  const step = () => {
    px = frame(gl, st);
    if (++n < frames) requestAnimationFrame(step);
    else postMessage({ px, error: gl.getError() });
  };
  requestAnimationFrame(step);
};
