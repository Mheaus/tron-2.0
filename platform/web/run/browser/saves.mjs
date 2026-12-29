// Export and import of the player data as a zip file, with the paths of the run dir (Save/, Profiles/ and the settings).
import { PERSISTENT_DIRS, PERSISTENT_FILES, readPersistEntries, replacePersistEntries } from './files.mjs';

const ROOT = '/persist/';
const FILE_MODE = 0o100666;
const DIR_MODE = 0o40777;
const MAX_BYTES = 1024 * 1024 * 1024;
// The zip comment of an export. Another zip, for example of the macOS version, gives only Save and Profiles:
// its screen settings are for another computer.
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

async function inflate(bytes, size) {
  const out = new Uint8Array(size);
  let done = 0;
  for await (const chunk of new Blob([bytes]).stream().pipeThrough(new DecompressionStream('deflate-raw'))) {
    if (done + chunk.length > size) throw new Error('a file of the zip is larger than its size field');
    out.set(chunk, done);
    done += chunk.length;
  }
  return out.subarray(0, done);
}

// Reads the player data of an export, or of a zip that another tool made. A folder has no contents.
export async function readZip(buffer) {
  const bytes = new Uint8Array(buffer);
  const view = new DataView(buffer);
  let end = bytes.length - 22;
  while (end >= 0 && view.getUint32(end, true) !== 0x06054b50) end--;
  if (end < 0) throw new Error('it is not a zip file');
  const decoder = new TextDecoder();
  const isExport = decoder.decode(bytes.subarray(end + 22)) === EXPORT_COMMENT;
  const files = [];
  let total = 0;
  let at = view.getUint32(end + 16, true);
  for (let left = view.getUint16(end + 10, true); left > 0; left--) {
    if (at + 46 > end || view.getUint32(at, true) !== 0x02014b50) throw new Error('the zip is damaged');
    const [flags, method] = [view.getUint16(at + 8, true), view.getUint16(at + 10, true)];
    const [crc, packed, size] = [16, 20, 24].map((field) => view.getUint32(at + field, true));
    const [nameSize, extraSize, commentSize] = [28, 30, 32].map((field) => view.getUint16(at + field, true));
    const name = decoder.decode(bytes.subarray(at + 46, at + 46 + nameSize));
    const local = view.getUint32(at + 42, true);
    at += 46 + nameSize + extraSize + commentSize;
    const path = playerDataPath(name, isExport);
    if (!path) continue;
    if (name.endsWith('/')) {
      files.push({ path });
      continue;
    }
    if (flags & 1) throw new Error('the zip has a password');
    if (method !== 0 && method !== 8) throw new Error(`${name} has an unknown compression`);
    total += size;
    if (total > MAX_BYTES) throw new Error('the zip is too large');
    const start = local + 30 + view.getUint16(local + 26, true) + view.getUint16(local + 28, true);
    const data = bytes.slice(start, start + packed);
    const contents = method === 8 ? await inflate(data, size) : data;
    if (contents.length !== size || crc32(contents) !== crc) throw new Error(`${name} is damaged`);
    files.push({ path, contents });
  }
  return files;
}

// The path below the run dir, or null. A zip of another tool can hold a folder around Save and Profiles.
function playerDataPath(name, isExport) {
  const parts = name.split('/').filter((part) => part && part !== '.');
  if (!parts.length || parts.includes('..') || parts[0] === '__MACOSX' || parts.at(-1).startsWith('.')) return null;
  if (isExport && parts.length === 1 && PERSISTENT_FILES.includes(parts[0])) return parts[0];
  const top = parts.findIndex((part) => PERSISTENT_DIRS.includes(part));
  return top < 0 || (isExport && top > 0) ? null : parts.slice(top).join('/');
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
  const files = await readZip(await file.arrayBuffer());
  const saves = files.filter(({ path }) => isSave(path)).length;
  if (!saves) throw new Error('it holds no saves in a folder with the name Save');
  return { files, saves };
}

// Replaces the top folders and the settings that the files hold, in one transaction: if it fails, the old data stays.
// An empty Profiles folder would stop the game at its start, so data without profiles keeps the present ones.
export function importSaves(files) {
  const timestamp = new Date();
  const folders = new Set(files.filter(({ contents }) => !contents).map(({ path }) => path));
  for (const { path } of files) {
    for (let cut = path.indexOf('/'); cut > 0; cut = path.indexOf('/', cut + 1)) folders.add(path.slice(0, cut));
  }
  const tops = new Set(files.map(({ path }) => path.split('/')[0]));
  return replacePersistEntries([...tops].map((name) => ROOT + name), [
    ...[...folders].map((path) => ({ path: ROOT + path, entry: { timestamp, mode: DIR_MODE } })),
    ...files.filter(({ contents }) => contents).map(({ path, contents }) => ({ path: ROOT + path, entry: { timestamp, mode: FILE_MODE, contents } })),
  ]);
}
