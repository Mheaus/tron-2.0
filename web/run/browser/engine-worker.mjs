// Runs the engine. The retail files are mounted read-only with WORKERFS (File objects, no copy).
import createLithtech from '/build/OUT/Lithtech.mjs';
import { makeRunDir, REZ_ARGS } from '/run/rundir.mjs';
import { makeInputReader } from './input.mjs';
import { makeAudioBridge } from './audio.mjs';

const MODULES = {
  cshell: '/build/NOLF2/ClientShellDLL/TRON/libCShell.so',
  object: '/build/NOLF2/ObjectDLL/TRON/libObject.lto',
  clientfx: '/build/NOLF2/ClientFxDLL/libClientFx.fxd',
};

// WORKERFS reads each read() with FileReaderSync, which costs 0.1-1 ms per call, and the engine
// does many small reads. This cache reads whole blocks and keeps the most recent ones.
const BLOCK = 256 * 1024;
const CACHE_BLOCKS = 256;
const cache = new Map();
const reader = new FileReaderSync();
const stats = { reads: 0, blockReads: 0 };

function block(blob, index) {
  const key = blob;
  let blocks = cache.get(key);
  if (!blocks) cache.set(key, (blocks = new Map()));
  let data = blocks.get(index);
  if (data) {
    blocks.delete(index);
    blocks.set(index, data);
    return data;
  }
  data = new Uint8Array(reader.readAsArrayBuffer(blob.slice(index * BLOCK, (index + 1) * BLOCK)));
  stats.blockReads++;
  blocks.set(index, data);
  let total = 0;
  for (const b of cache.values()) total += b.size;
  if (total > CACHE_BLOCKS) {
    for (const b of cache.values()) {
      if (b.size > 0) { b.delete(b.keys().next().value); break; }
    }
  }
  return data;
}

function cachedRead(stream, buffer, offset, length, position) {
  const blob = stream.node.contents;
  if (position >= blob.size) return 0;
  const end = Math.min(blob.size, position + length);
  stats.reads++;
  let done = 0;
  for (let pos = position; pos < end;) {
    const index = Math.floor(pos / BLOCK);
    const data = block(blob, index);
    const from = pos - index * BLOCK;
    const n = Math.min(end - pos, data.length - from);
    buffer.set(data.subarray(from, from + n), offset + done);
    done += n;
    pos += n;
  }
  return done;
}

// Only the top folder and Profiles are needed to boot.
const wanted = (p) => !p.includes('/') || p.startsWith('Profiles/');

self.onmessage = async ({ data: { files, paths, inputBuffer, audioState } }) => {
  const post = (s) => self.postMessage(s);
  const modules = {};
  for (const [key, url] of Object.entries(MODULES)) {
    modules[key] = new Uint8Array(await (await fetch(url)).arrayBuffer());
  }
  const blobs = files.map((data, i) => ({ name: paths[i], data })).filter((b) => wanted(b.name));
  post(`worker: ${blobs.length} retail files, side modules ${Object.values(modules).map((m) => m.length).join(' ')} bytes`);
  try {
    await createLithtech({
      webInput: {
        take: makeInputReader(inputBuffer),
        wantPointerLock: (want) => self.postMessage({ type: 'pointerLock', want }),
      },
      webAudio: makeAudioBridge(audioState, (msg, transfer) => self.postMessage(msg, transfer)),
      arguments: REZ_ARGS,
      print: post,
      printErr: post,
      preRun: [(Module) => {
        Module.FS.mkdir('/data');
        Module.WORKERFS.stream_ops.read = cachedRead;
        Module.FS.mount(Module.WORKERFS, { blobs }, '/data');
        setInterval(() => post(`file reads: ${stats.reads}, block reads: ${stats.blockReads}`), 10000);
        makeRunDir(Module.FS, '/data', modules, post);
      }],
      onExit: (code) => post(`engine exited with code ${code}`),
      onAbort: (what) => post(`engine aborted: ${what}`),
    });
  } catch (e) {
    post(`engine failed: ${e?.stack ?? e}`);
  }
};
