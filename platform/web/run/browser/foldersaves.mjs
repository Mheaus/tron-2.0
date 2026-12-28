// Copy of the player data in a folder of the computer (File System Access API: Chrome and Edge). IndexedDB stays
// the store that the game loads. The page writes only in its own subfolder, so it never touches a game folder.
import { PERSISTENT_DIRS, PERSISTENT_FILES, readPersistEntries } from './files.mjs';

const ROOT = '/persist/';
const SUBFOLDER = 'Tron 2.0 browser saves';
// Names the browser that wrote the folder last. If it is another one, the page asks which saves to keep.
const OWNER_FILE = 'written-by.txt';

export const folderSavesAvailable = () => typeof self.showDirectoryPicker === 'function';

function settingsStore(mode, run) {
  return new Promise((resolve, reject) => {
    const open = indexedDB.open('tron2-page', 1);
    open.onupgradeneeded = () => open.result.createObjectStore('settings');
    open.onerror = () => reject(open.error);
    open.onsuccess = () => {
      const tx = open.result.transaction('settings', mode);
      const request = run(tx.objectStore('settings'));
      tx.oncomplete = () => { open.result.close(); resolve(request.result); };
      tx.onabort = () => { open.result.close(); reject(tx.error); };
    };
  });
}
const getSetting = (key) => settingsStore('readonly', (store) => store.get(key));
const putSetting = (key, value) => settingsStore('readwrite', (store) => store.put(value, key));

async function browserId() {
  let id = await getSetting('id');
  if (!id) await putSetting('id', id = crypto.randomUUID());
  return id;
}

async function folderOf(root, parts, create) {
  let dir = root;
  for (const part of parts) dir = await dir.getDirectoryHandle(part, { create });
  return dir;
}

async function writeFile(root, path, contents) {
  const parts = path.split('/');
  const name = parts.pop();
  const file = await (await folderOf(root, parts, true)).getFileHandle(name, { create: true });
  const out = await file.createWritable();
  await out.write(contents);
  await out.close();
}

const isMissing = (e) => e.name === 'NotFoundError';

async function remove(root, path) {
  const parts = path.split('/');
  const name = parts.pop();
  try {
    await (await folderOf(root, parts, false)).removeEntry(name, { recursive: true });
  } catch (e) {
    if (!isMissing(e)) throw e;
  }
}

async function* walk(dir, prefix = '') {
  for await (const [name, handle] of dir.entries()) {
    const path = prefix + name;
    if (!prefix && !PERSISTENT_DIRS.includes(name) && !PERSISTENT_FILES.includes(name)) continue;
    if (handle.kind === 'directory') {
      yield { path };
      yield* walk(handle, `${path}/`);
    } else if (!/\.crswap$|^\.DS_Store$/.test(name)) yield { path, handle };
  }
}

export class FolderSaves {
  // onStatus(text, failed)
  constructor(onStatus) {
    this.onStatus = onStatus;
    this.parent = null;
    this.root = null;
    this.queue = Promise.resolve();
  }

  get name() { return this.parent?.name ?? ''; }

  async restore() {
    this.parent = folderSavesAvailable() ? await getSetting('folder') ?? null : null;
    return !!this.parent;
  }

  // Needs a click of the player.
  async pick() {
    const picked = await self.showDirectoryPicker({ id: 'tron2-saves', mode: 'readwrite', startIn: 'documents' });
    this.parent = picked;
    await this.connect();
    await putSetting('folder', picked);
  }

  // Asks for the permission again after a reload. Needs a click of the player.
  async connect() {
    const access = { mode: 'readwrite' };
    if (await this.parent.queryPermission(access) !== 'granted' && await this.parent.requestPermission(access) !== 'granted') return false;
    this.root = this.parent.name === SUBFOLDER ? this.parent : await this.parent.getDirectoryHandle(SUBFOLDER, { create: true });
    return true;
  }

  async forget() {
    this.parent = this.root = null;
    await putSetting('folder', null);
  }

  // The saves of the folder, if another browser wrote them.
  async foreignFiles() {
    let owner = null;
    try {
      owner = await (await (await this.root.getFileHandle(OWNER_FILE)).getFile()).text();
    } catch (e) {
      if (!isMissing(e)) throw e;
    }
    if (owner === await browserId()) return null;
    const files = [];
    for await (const { path, handle } of walk(this.root)) {
      files.push(handle ? { path, contents: new Uint8Array(await (await handle.getFile()).arrayBuffer()) } : { path });
    }
    return files.some(({ path }) => /\.sav$/i.test(path)) ? files : null;
  }

  // Makes the folder equal to the player data of this browser. Old files go last: a stop on the way loses nothing.
  writeAll() {
    return this.run(async () => {
      const entries = await readPersistEntries();
      await this.write(entries);
      const kept = new Set(entries.map(({ path }) => path.slice(ROOT.length)));
      const old = [];
      for await (const { path } of walk(this.root)) if (!kept.has(path)) old.push(path);
      for (const path of old) await remove(this.root, path);
      await writeFile(this.root, OWNER_FILE, await browserId());
    });
  }

  // The same change that the page writes to IndexedDB.
  mirror(entries, removed) {
    if (!this.root) return;
    this.run(async () => {
      for (const path of removed) await remove(this.root, path.slice(ROOT.length));
      await this.write(entries);
    });
  }

  async write(entries) {
    for (const { path, entry } of entries) {
      const name = path.slice(ROOT.length);
      if (entry.contents) await writeFile(this.root, name, entry.contents);
      else await folderOf(this.root, name.split('/'), true);
    }
  }

  // One change at a time, in order.
  run(job) {
    this.queue = this.queue.then(job).then(
      () => this.onStatus(`Saved to the folder ${this.name} at ${new Date().toLocaleTimeString()}.`, false),
      (e) => this.onStatus(`The folder ${this.name} was not written (${e.message}). The saves are still in this browser.`, true),
    );
    return this.queue;
  }
}
