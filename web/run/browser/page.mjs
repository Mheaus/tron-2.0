// Starts the engine Worker with the folder that the user picked, and shows its log.
import { createInputBuffer, InputWriter, attachInput } from './input.mjs';
import { createAudioStateBuffer, AudioPlayer } from './audio.mjs';

const input = document.getElementById('dir');
const canvas = document.getElementById('screen');
const overlay = document.getElementById('overlay');
const logView = document.getElementById('log');
const t0 = performance.now();

function log(line) {
  const text = `[${((performance.now() - t0) / 1000).toFixed(2).padStart(7)}] ${line}`;
  console.log(text);
  logView.textContent += `${text}\n`;
}

log(`crossOriginIsolated=${self.crossOriginIsolated}`);

const inputBuffer = createInputBuffer();
const writer = new InputWriter(inputBuffer);
const inputControl = attachInput({ canvas, overlay, writer, log });
// For tests: headless Chromium gives no movementX under pointer lock.
self.lithtechInput = writer;

input.addEventListener('change', () => {
  // Drop the top folder from each path. WebKit clears webkitRelativePath in a Worker, so send it.
  const files = [...input.files];
  const paths = files.map((f) => f.webkitRelativePath.split('/').slice(1).join('/'));
  log(`picked ${files.length} files`);
  // The folder pick is a user gesture, so the AudioContext can start here.
  const audioState = createAudioStateBuffer();
  const audio = new AudioPlayer(audioState, log);
  audio.resume();
  canvas.addEventListener('mousedown', () => audio.resume());
  const worker = new Worker(new URL('engine-worker.mjs', import.meta.url), { type: 'module' });
  worker.onmessage = ({ data }) => {
    if (typeof data === 'string') log(data);
    else if (data.type === 'audio') audio.handle(data);
    else if (data.type === 'pointerLock') inputControl.wantPointerLock(data.want);
  };
  worker.onerror = (e) => log(`worker error: ${e.message}`);
  worker.postMessage({ files, paths, inputBuffer, audioState });
  inputControl.start();
});
