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
  const files = readZip(await makeZip([save, folder, profile, settings]).arrayBuffer());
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

test('a damaged file, a cut file, another zip and a foreign path are refused', async () => {
  const zip = new Uint8Array(await makeZip([save]).arrayBuffer());
  assert.throws(() => readZip(zip.slice(0, -1).buffer), /not an export/);
  assert.throws(() => readZip(zip.slice(0, 5000).buffer), /not an export/);
  assert.throws(() => readZip(new ArrayBuffer(3)), /not an export/);
  zip[500] ^= 1;
  assert.throws(() => readZip(zip.buffer), /damaged/);
  for (const name of ['Save/../../x', 'Game.rez', '../Save/x', 'Other/x']) {
    const other = await makeZip([{ ...save, name }]).arrayBuffer();
    assert.throws(() => readZip(other), /not player data/, name);
  }
});
