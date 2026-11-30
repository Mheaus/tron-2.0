// Dev only (web/run/safari-host.mjs): fills OPFS as a folder pick does, from the 127.0.0.1 server,
// for a browser that no script can drive through the folder picker. Then it opens ?next.
//   ?remove removes the copy and the IndexedDB player data instead.
const query = new URLSearchParams(location.search);
const out = document.getElementById('out');
const log = (line) => {
  out.textContent += `${line}\n`;
  fetch('/log', { method: 'POST', body: `seed: ${line}` });
};

if (query.has('remove')) {
  const root = await navigator.storage.getDirectory();
  await root.removeEntry('tron2', { recursive: true }).then(() => log('removed tron2'), (e) => log(`no tron2 (${e.name})`));
  await new Promise((resolve) => {
    const r = indexedDB.deleteDatabase('/persist');
    r.onsuccess = r.onerror = r.onblocked = resolve;
  });
  const est = await navigator.storage.estimate();
  log(`removed the player data; usage now ${est.usage} bytes`);
  log('done');
} else {
  const worker = new Worker(new URL('seed-worker.mjs', import.meta.url), { type: 'module' });
  worker.onmessage = ({ data }) => {
    log(data);
    if (data.startsWith('seeded')) {
      worker.terminate();
      location.href = query.get('next');
    }
  };
  worker.onerror = (e) => log(`seed worker error: ${e.message}`);
  worker.postMessage(await (await fetch('/dev-game/list.json')).json());
}
