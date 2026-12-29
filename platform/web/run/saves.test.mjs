// node --test platform/web/run/saves.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { makeZip, readZip } from './browser/saves.mjs';

const date = new Date();
const save = { name: 'Save/Player/SinglePlayer/Quick.sav', date, bytes: Uint8Array.from({ length: 70000 }, (_, i) => i * 7) };
const folder = { name: 'Save/Player/SinglePlayer/QuickSave/', date, bytes: new Uint8Array(0) };
const profile = { name: 'Profiles/Zoé.txt', date, bytes: new TextEncoder().encode('name') };
const settings = { name: 'display.cfg', date, bytes: new Uint8Array(0) };

test('an export gives back its files and its empty folders', async () => {
  const files = await readZip(await makeZip([save, folder, profile, settings]).arrayBuffer());
  assert.deepEqual(files, [
    { path: save.name, contents: save.bytes }, { path: folder.name.slice(0, -1) },
    { path: profile.name, contents: profile.bytes }, { path: settings.name, contents: settings.bytes },
  ]);
});

test('the unzip tool of the system reads an export', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'saves-'));
  try {
    fs.writeFileSync(path.join(dir, 'a.zip'), Buffer.from(await makeZip([save, folder]).arrayBuffer()));
    execFileSync('unzip', ['-q', 'a.zip'], { cwd: dir });
    assert.deepEqual(new Uint8Array(fs.readFileSync(path.join(dir, save.name))), save.bytes);
    assert.ok(fs.statSync(path.join(dir, folder.name)).isDirectory());
  } finally {
    fs.rmSync(dir, { recursive: true });
  }
});

test('a zip of the macOS version, with a folder around, gives Save and Profiles but not the settings', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'saves-'));
  try {
    const top = path.join(dir, 'Tron2');
    for (const { name, bytes } of [save, profile, settings]) {
      fs.mkdirSync(path.join(top, path.dirname(name)), { recursive: true });
      fs.writeFileSync(path.join(top, name), bytes);
    }
    fs.mkdirSync(path.join(top, folder.name));
    execFileSync('zip', ['-qr', 'b.zip', 'Tron2'], { cwd: dir });
    const files = await readZip(new Uint8Array(fs.readFileSync(path.join(dir, 'b.zip'))).buffer);
    assert.deepEqual(files.filter((f) => f.contents).sort((a, b) => (a.path < b.path ? -1 : 1)), [
      { path: profile.name, contents: profile.bytes }, { path: save.name, contents: save.bytes },
    ]);
    assert.ok(files.some((f) => f.path === folder.name.slice(0, -1) && !f.contents));
  } finally {
    fs.rmSync(dir, { recursive: true });
  }
});

test('a damaged file, a cut file and a foreign path are refused', async () => {
  const zip = new Uint8Array(await makeZip([save]).arrayBuffer());
  await assert.rejects(readZip(zip.slice(0, 5000).buffer), /not a zip/);
  await assert.rejects(readZip(new ArrayBuffer(3)), /not a zip/);
  zip[500] ^= 1;
  await assert.rejects(readZip(zip.buffer), /damaged/);
  for (const name of ['Save/../../x', 'Game.rez', '../Save/x', 'Other/x', '__MACOSX/Save/x', 'Save/.DS_Store']) {
    assert.deepEqual(await readZip(await makeZip([{ ...save, name }]).arrayBuffer()), [], name);
  }
});
