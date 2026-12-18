// node --test tools/replay/rec.test.mjs
import { test } from "node:test";
import assert from "node:assert/strict";
import { writeFileSync, mkdtempSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { readRecording, parseTime, rgAt, stateAt, objectsAt, commandAt } from "./rec.mjs";

// Two writers in chunks (the server lines come before the header), a driver line, a load, and a cut last line.
const LINES = [
  { k: "drv", w: 1000990, x: "game pid 1" },
  { k: "world", t: 5, n: "worlds/retailsingleplayer/m01-01", same: 0, rg: 0 },
  { k: "clk", t: 5, rg: 0, gt: 1 },
  { k: "sp", t: 6, id: 1, kd: "ai", c: "CAIHuman", n: "noname5", d: [24, 52, 24], al: "bad", mhp: 100, p: [0, 0, 0], hp: 100 },
  { k: "u", t: 1006, id: 1, p: [100, 0, 0] },
  { k: "clk", t: 1005, rg: 2000, gt: 3 },
  { k: "hdr", t: 0, v: 1, wall: 1000000, pid: 1, build: "x", hz: 10 },
  { k: "bot", t: 10, gt: 1.0, id: "s1", ph: "start", x: "goto 0 0 0" },
  { k: "bot", t: 900, gt: 2.8, id: "s1", ph: "ok", x: "at (0 0 0)" },
  { k: "bot", t: 1500, gt: 4.0, id: "s2", ph: "start", x: "load 3" },
  { k: "world", t: 1600, n: "worlds/retailsingleplayer/m01-01", same: 1, rg: 3000 },
  { k: "sp", t: 1601, id: 1, kd: "player", c: "CTronPlayerObj", n: "Player", d: [24, 53, 24], p: [5, 5, 5], hp: 50 },
];

async function load() {
  const dir = mkdtempSync(join(tmpdir(), "rec-test-"));
  const file = join(dir, "run.rec");
  writeFileSync(file, LINES.map((o) => JSON.stringify(o)).join("\n") + '\n{"k":"u","t":17');
  return readRecording(file);
}

test("skips the cut line and sorts the two writers by time", async () => {
  const run = await load();
  assert.equal(run.bad, 1);
  for (let i = 1; i < run.lines.length; i++) assert.ok(run.lines[i - 1].t <= run.lines[i].t);
  assert.equal(run.lines.find((o) => o.k === "drv").t, 990);
});

test("a world line starts a segment, and ids count again in it", async () => {
  const run = await load();
  assert.equal(run.segments.length, 2);
  assert.equal(run.segments[1].same, true);
  assert.equal(run.objects.get("0:1").name, "noname5");
  assert.equal(run.objects.get("1:1").name, "Player");
  assert.equal(run.objects.get("0:1").t1, 1600);
  assert.equal(run.playerName, "Player");
});

test("the state of an object folds its changes", async () => {
  const run = await load();
  const ob = run.objects.get("0:1");
  assert.deepEqual(stateAt(ob, 500).p, [0, 0, 0]);
  assert.deepEqual(stateAt(ob, 1200).p, [100, 0, 0]);
  assert.equal(stateAt(ob, 1200).hp, 100);
  assert.equal(stateAt(ob, 1601), null);
  assert.deepEqual(objectsAt(run, 1601).map((r) => r.ob.name), ["Player"]);
});

test("time forms: game seconds, bot time, command id", async () => {
  const run = await load();
  assert.equal(rgAt(run, 505), 1);
  assert.equal(parseTime(run, "1"), 505);
  assert.equal(parseTime(run, "s2"), 1500);
  assert.equal(parseTime(run, "gt:2.8"), 900);
  assert.equal(parseTime(run, "+0.5", 505), 755);
  assert.equal(commandAt(run, 500).id, "s1");
  assert.equal(commandAt(run, 1000), null);
});
