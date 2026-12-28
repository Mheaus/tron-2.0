// Export and import of the player data as a zip file, with the paths of the run dir (Save/, Profiles/ and the settings).
import { PERSISTENT_DIRS, PERSISTENT_FILES, readPersistEntries, replacePersistEntries } from './files.mjs';

const ROOT = '/persist/';
const FILE_MODE = 0o100666;
const DIR_MODE = 0o40777;
// The zip comment of an export. The import takes no other zip: a save of the macOS version does not load in the browser.
const EXPORT_COMMENT = 'tron2-web-saves';

const CRC_TABLE = Uint32Array.from({ length: 256 }, (_, n) => {
  for (let bit = 0; bit < 8; bit++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1;
  return n;
});

function crc32(bytes) {
  let crc = 0xffffffff;
  for (const byte of bytes) crc = CRC_TABLE[(crc ^ byte) & 255] ^ (crc >>> 8);
  return (crc ^ 0xffffffff) >>> 0;
}

function dosTime(date) {
  const day = ((Math.max(date.getFullYear(), 1980) - 1980) << 9) | ((date.getMonth() + 1) << 5) | date.getDate();
  return ((day << 16) | (date.getHours() << 11) | (date.getMinutes() << 5) | (date.getSeconds() >> 1)) >>> 0;
}

// files: [{ name, date, bytes }]. The files are stored without compression. The name of a folder ends with "/".
export function makeZip(files) {
  const encoder = new TextEncoder();
  const parts = [];
  const directory = [];
  let offset = 0;
  for (const { name, date, bytes } of files) {
    const nameBytes = encoder.encode(name);
    const fields = new DataView(new ArrayBuffer(26));
    fields.setUint16(0, 20, true);
    fields.setUint16(2, 0x800, true); // The name is UTF-8.
    fields.setUint32(6, dosTime(date), true);
    fields.setUint32(10, crc32(bytes), true);
    fields.setUint32(14, bytes.length, true);
    fields.setUint32(18, bytes.length, true);
    fields.setUint16(22, nameBytes.length, true);
    const central = new DataView(new ArrayBuffer(46));
    central.setUint32(0, 0x02014b50, true);
    central.setUint16(4, 20, true);
    new Uint8Array(central.buffer).set(new Uint8Array(fields.buffer), 6);
    central.setUint32(42, offset, true);
    directory.push(new Uint8Array(central.buffer), nameBytes);
    parts.push(Uint8Array.of(0x50, 0x4b, 3, 4), new Uint8Array(fields.buffer), nameBytes, bytes);
    offset += 30 + nameBytes.length + bytes.length;
  }
  const commentBytes = encoder.encode(EXPORT_COMMENT);
  const end = new DataView(new ArrayBuffer(22));
  end.setUint32(0, 0x06054b50, true);
  end.setUint16(8, files.length, true);
  end.setUint16(10, files.length, true);
  end.setUint32(12, directory.reduce((sum, part) => sum + part.length, 0), true);
  end.setUint32(16, offset, true);
  end.setUint16(20, commentBytes.length, true);
  return new Blob([...parts, ...directory, new Uint8Array(end.buffer), commentBytes], { type: 'application/zip' });
}

// Reads a zip of makeZip. A folder has no contents.
export function readZip(buffer) {
  const bytes = new Uint8Array(buffer);
  const view = new DataView(buffer);
  let end = bytes.length - 22;
  while (end >= 0 && view.getUint32(end, true) !== 0x06054b50) end--;
  const decoder = new TextDecoder();
  if (end < 0 || decoder.decode(bytes.subarray(end + 22)) !== EXPORT_COMMENT) throw new Error('it is not an export of this page');
  const files = [];
  let at = view.getUint32(end + 16, true);
  for (let left = view.getUint16(end + 10, true); left > 0; left--) {
    const size = view.getUint32(at + 24, true);
    const nameSize = view.getUint16(at + 28, true);
    const name = decoder.decode(bytes.subarray(at + 46, at + 46 + nameSize));
    const start = view.getUint32(at + 42, true) + 30 + nameSize;
    const contents = bytes.slice(start, start + size);
    if (contents.length !== size || crc32(contents) !== view.getUint32(at + 16, true)) throw new Error(`${name} is damaged`);
    if (!isPlayerData(name)) throw new Error(`${name} is not player data`);
    files.push(name.endsWith('/') ? { path: name.slice(0, -1) } : { path: name, contents });
    at += 46 + nameSize;
  }
  return files;
}

function isPlayerData(name) {
  const parts = name.split('/');
  return !parts.includes('..') && (parts.length > 1 ? PERSISTENT_DIRS : PERSISTENT_FILES).includes(parts[0]);
}

const isSave = (path) => /\.sav$/i.test(path);

export async function exportSaves() {
  // The game cannot load a save without its folders, and these can be empty.
  const files = (await readPersistEntries()).map(({ path, entry }) => ({
    name: path.slice(ROOT.length) + (entry.contents ? '' : '/'), date: new Date(entry.timestamp), bytes: new Uint8Array(entry.contents ?? 0),
  }));
  return { blob: makeZip(files), saves: files.filter((f) => isSave(f.name)).length };
}

export async function countSaves() {
  return (await readPersistEntries()).filter(({ path }) => isSave(path)).length;
}

export async function readSavesZip(file) {
  const files = readZip(await file.arrayBuffer());
  return { files, saves: files.filter(({ path }) => isSave(path)).length };
}

// Replaces the player data in one transaction: if it fails, the old data stays.
export function importSaves(files) {
  const timestamp = new Date();
  return replacePersistEntries([...PERSISTENT_DIRS, ...PERSISTENT_FILES].map((name) => ROOT + name), files.map(({ path, contents }) => ({
    path: ROOT + path,
    entry: contents ? { timestamp, mode: FILE_MODE, contents } : { timestamp, mode: DIR_MODE },
  })));
}
