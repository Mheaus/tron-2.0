// Starts the engine Worker with the folder that the user picked, and shows its log.
const input = document.getElementById('dir');
const logView = document.getElementById('log');
const t0 = performance.now();

function log(line) {
  const text = `[${((performance.now() - t0) / 1000).toFixed(2).padStart(7)}] ${line}`;
  console.log(text);
  logView.textContent += `${text}\n`;
}

log(`crossOriginIsolated=${self.crossOriginIsolated}`);

input.addEventListener('change', () => {
  // Drop the top folder from each path. WebKit clears webkitRelativePath in a Worker, so send it.
  const files = [...input.files];
  const paths = files.map((f) => f.webkitRelativePath.split('/').slice(1).join('/'));
  log(`picked ${files.length} files`);
  const worker = new Worker(new URL('engine-worker.mjs', import.meta.url), { type: 'module' });
  worker.onmessage = (e) => log(e.data);
  worker.onerror = (e) => log(`worker error: ${e.message}`);
  worker.postMessage({ files, paths });
});
