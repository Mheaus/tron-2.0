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

let worker = null;

// files and paths: from the folder pick, or null to use the copy in OPFS.
function start(files, paths) {
  if (worker) return;
  // The folder pick and the button click are user gestures, so the AudioContext can start here.
  const audioState = createAudioStateBuffer();
  const audio = new AudioPlayer(audioState, log);
  audio.resume();
  canvas.addEventListener('mousedown', () => audio.resume());
  worker = new Worker(new URL('engine-worker.mjs', import.meta.url), { type: 'module' });
  worker.onmessage = ({ data }) => {
    if (typeof data === 'string') log(data);
    else if (data.type === 'audio') audio.handle(data);
    else if (data.type === 'pointerLock') inputControl.wantPointerLock(data.want);
  };
  worker.onerror = (e) => log(`worker error: ${e.message}`);
  const query = new URLSearchParams(location.search);
  const args = query.getAll('arg');
  // env=NAME=value sets an engine environment variable, for example env=LT_DEBUG_GL=1.
  const env = Object.fromEntries(query.getAll('env').map((e) => [e.slice(0, e.indexOf('=')), e.slice(e.indexOf('=') + 1)]));
  // The engine draws with WebGL 2 in the Worker. The page keeps the element for input and layout.
  const offscreen = canvas.transferControlToOffscreen();
  worker.postMessage({ files, paths, inputBuffer, audioState, args, env, canvas: offscreen }, [offscreen]);
  inputControl.start();
}

// The Worker writes the player data to IndexedDB after each change; also ask when the page goes away.
const requestSync = (reason) => worker?.postMessage({ cmd: 'sync', reason });
document.addEventListener('visibilitychange', () => { if (document.hidden) requestSync('page hidden'); });
window.addEventListener('pagehide', () => requestSync('pagehide'));

input.addEventListener('change', () => {
  // Drop the top folder from each path. WebKit clears webkitRelativePath in a Worker, so send it.
  const files = [...input.files];
  const paths = files.map((f) => f.webkitRelativePath.split('/').slice(1).join('/'));
  log(`picked ${files.length} files`);
  start(files, paths);
});

const resume = document.getElementById('resume');
resume.addEventListener('click', () => {
  log('starting with the OPFS copy');
  start(null, null);
});
navigator.storage.getDirectory()
  .then((root) => root.getDirectoryHandle('tron2'))
  .then((dir) => dir.getFileHandle('manifest.json'))
  .then(() => { resume.hidden = false; log('an OPFS copy of the game files exists'); })
  .catch(() => {});
