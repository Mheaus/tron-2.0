// Runs the engine. The retail archives come from OPFS (or from the picked File objects if OPFS fails),
// mounted read-only with WORKERFS and read through a block cache. The player data is on IDBFS.
import createLithtech from '/build/OUT/Lithtech.mjs';
import { makeRunDir, REZ_ARGS } from '/run/rundir.mjs';
import { makeInputReader } from './input.mjs';
import { makeAudioBridge } from './audio.mjs';
import { wanted, prepareArchives, makeCachedRead, mountPersistent, copyThroughOnClose, PERSISTENT_FILES } from './files.mjs';

const MODULES = {
  cshell: '/build/NOLF2/ClientShellDLL/TRON/libCShell.so',
  object: '/build/NOLF2/ObjectDLL/TRON/libObject.lto',
  clientfx: '/build/NOLF2/ClientFxDLL/libClientFx.fxd',
};

const post = (s) => self.postMessage(s);
// The page shows these to the player: a step of the start, the progress of the copy, a storage error.
const phase = (name) => self.postMessage({ type: 'phase', name });
let lastProgress = 0;
const progress = (done, total) => {
  const now = performance.now();
  if (done < total && now - lastProgress < 100) return;
  lastProgress = now;
  self.postMessage({ type: 'progress', done, total });
};
const storageError = (info) => self.postMessage({ type: 'storageError', ...info });
let persist = null;

async function start({ files, paths, inputBuffer, audioState, args = [], env = {}, canvas, workerSync = true }) {
  // Safari and older browsers have an OffscreenCanvas without WebGL 2 in a Worker.
  if (!new OffscreenCanvas(1, 1).getContext('webgl2')) {
    self.postMessage({ type: 'fatal', reason: 'webgl2-worker' });
    throw new Error('no WebGL 2 on an OffscreenCanvas in this Worker');
  }
  phase('modules');
  const modules = {};
  for (const [key, url] of Object.entries(MODULES)) {
    const response = await fetch(url);
    if (!response.ok) throw new Error(`${url}: HTTP ${response.status}`);
    modules[key] = new Uint8Array(await response.arrayBuffer());
  }
  const entries = files
    ? files.map((file, i) => ({ name: paths[i], file })).filter((e) => wanted(e.name))
    : null;
  phase(files ? 'copy' : 'open');
  const blobs = await prepareArchives(entries, post, progress, storageError);
  phase('engine');
  // The engine writes the wasm heap size every 10 s with its frame report; this also covers long frames.
  setInterval(() => post(`worker: JS heap ${performance.memory ? (performance.memory.usedJSHeapSize / 1e6).toFixed(0) : '?'} MB`), 10000);
  post(`worker: ${blobs.length} retail files, side modules ${Object.values(modules).map((m) => m.length).join(' ')} bytes`);
  const cachedRead = makeCachedRead();
  await createLithtech({
    webInput: {
      take: makeInputReader(inputBuffer),
      wantPointerLock: (want) => self.postMessage({ type: 'pointerLock', want }),
    },
    webAudio: makeAudioBridge(audioState, (msg, transfer) => self.postMessage(msg, transfer)),
    canvas,
    arguments: [...REZ_ARGS, ...args],
    print: post,
    printErr: post,
    preRun: [(Module) => {
      Object.assign(Module.ENV, env);
      // A Worker has no document: the WebGL context finds the OffscreenCanvas by this name.
      Module.specialHTMLTargets['#canvas'] = canvas;
      if (Object.keys(env).length) post(`worker: engine environment ${JSON.stringify(env)}`);
      Module.FS.mkdir('/data');
      Module.WORKERFS.stream_ops.read = cachedRead.read;
      Module.FS.mount(Module.WORKERFS, { blobs }, '/data');
      setInterval(() => post(`file reads: ${cachedRead.stats.reads}, block reads: ${cachedRead.stats.blockReads}`), 10000);
      persist = mountPersistent(Module, post, () => {
        // Before the run dir, so the page also mirrors the first seed of the player data.
        copyThroughOnClose(Module.FS, '/run', (entries, removed) => self.postMessage({ type: 'persistEntries', entries, removed },
          entries.filter((e) => e.entry.contents).map((e) => e.entry.contents.buffer)));
        makeRunDir(Module.FS, '/data', modules, post, { persistDir: '/persist', persistentFiles: PERSISTENT_FILES });
      }, workerSync);
    }],
    onExit: (code) => post(`engine exited with code ${code}`),
    onAbort: (what) => post(`engine aborted: ${what}`),
  });
}

// A thrown value that is not an Error shows as "[object Object]" in the page's worker error.
const describeError = (e) => e?.stack ?? (typeof e === 'object' ? JSON.stringify(e, Object.getOwnPropertyNames(e ?? {})) : String(e));
self.addEventListener('error', (e) => post(`worker: uncaught ${describeError(e.error ?? e.message)}`));
self.addEventListener('unhandledrejection', (e) => post(`worker: unhandled rejection ${describeError(e.reason)}`));

self.onmessage = async ({ data }) => {
  if (data.cmd === 'sync') {
    persist?.sync(data.reason);
    return;
  }
  try {
    await start(data);
  } catch (e) {
    post(`engine failed: ${e?.stack ?? e}`);
    self.postMessage({ type: 'fatal', reason: 'start', detail: String(e?.message ?? e) });
  }
};
