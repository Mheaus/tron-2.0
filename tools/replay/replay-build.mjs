#!/usr/bin/env node
// Builds one HTML file that replays a run recording in 2D (LT_RECORD, docs/test-bot.md "Run recorder"). The file holds
// the viewer, the data and the floor map, and opens from disk with no server and no network.
//
// usage: replay-build.mjs <run.rec> [--out <file.html>] [--seg <i>[,<j>...]] [--from t] [--to t] [--no-map] [--game <dir>]
//   --out    default: run.html next to the recording
//   --seg    only these segments (see replay.mjs summary); --from/--to: only this time window (game seconds of the run,
//            or the other time forms of replay.mjs). Use them for a long run: one HTML file for 6 hours is too big.
//   --no-map no floors and walls; else tools/world/ltworld-map.mjs draws them from the level file of the player's data
//            (default ~/games/tron2, or TRON_GAME_DIR). The map goes into the HTML file only: keep it out of the repository.
import { spawnSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync, existsSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { readRecording, parseTime } from "./rec.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const argv = process.argv.slice(2);
const opts = {}, pos = [];
for (let i = 0; i < argv.length; i++) {
  if (argv[i] === "--no-map") opts.noMap = true;
  else if (argv[i].startsWith("--")) opts[argv[i].slice(2)] = argv[++i];
  else pos.push(argv[i]);
}
const file = pos[0];
if (!file) { console.error("usage: replay-build.mjs <run.rec> [--out file.html] [--seg i,j] [--from t] [--to t] [--no-map]"); process.exit(2); }
const run = await readRecording(file);
const out = resolve(opts.out ?? join(dirname(resolve(file)), "run.html"));

const segs = opts.seg ? new Set(opts.seg.split(",").map(Number)) : null;
let from = opts.from !== undefined ? parseTime(run, opts.from) : -Infinity;
let to = opts.to !== undefined ? parseTime(run, opts.to, from) : Infinity;
if (segs) {
  const chosen = run.segments.filter((s) => segs.has(s.i));
  from = Math.max(from, Math.min(...chosen.map((s) => s.t0)));
  to = Math.min(to, Math.max(...chosen.map((s) => s.t1)));
}
const keepSeg = (i) => !segs || segs.has(i);
const inWindow = (t) => t >= from && t <= to;

const segments = run.segments.filter((s) => keepSeg(s.i) && s.t1 >= from && s.t0 <= to).map((s) => ({ i: s.i, world: s.world, t0: s.t0, t1: s.t1, vols: s.map?.vols ?? [] }));
const segIds = new Set(segments.map((s) => s.i));
const objects = [];
for (const ob of run.objects.values()) {
  if (!segIds.has(ob.seg) || ob.t1 < from || ob.t0 > to) continue;
  const sp = ob.spawn;
  objects.push({
    key: ob.key, seg: ob.seg, kind: ob.kind, cls: ob.cls, name: ob.name, dims: ob.dims, t0: ob.t0, t1: ob.t1,
    al: sp.al, mhp: sp.mhp, tpl: sp.tpl, nt: sp.nt, fr: sp.fr, w0: sp.w,
    deltas: ob.deltas.map(({ t, ...f }) => [t, f]),
  });
}
// A damage line gets the kind of its victim: the viewer lists the damage to characters only.
const kindOf = (seg, id) => run.segments[seg]?.ids.get(id)?.kind;
const events = run.events.filter((e) => segIds.has(e.seg) && inWindow(e.t)).map(({ _n, ...e }) => (e.k === "dmg" ? { ...e, vk: kindOf(e.seg, e.v) } : e));
const player = run.player.filter((o) => inWindow(o.t)).map(({ _n, k, seg, ...o }) => o);
const paths = run.paths.filter((o) => inWindow(o.t)).map(({ _n, ...o }) => o);
const clocks = run.clocks;

const maps = {};
if (!opts.noMap) {
  const tmp = mkdtempSync(join(tmpdir(), "replay-map-"));
  for (const world of new Set(segments.map((s) => s.world))) {
    const r = spawnSync(process.execPath, [join(HERE, "..", "world", "ltworld-map.mjs"), "--out", tmp, ...(opts.game ? ["--game", opts.game] : []), world], { encoding: "utf8" });
    const svgFile = join(tmp, `${world}.svg`);
    if (r.status !== 0 || !existsSync(svgFile)) { console.error(`${world}: no floor map (${(r.stdout + r.stderr).trim().split("\n").pop()}); the viewer draws the AI volumes only`); continue; }
    const svg = readFileSync(svgFile, "utf8");
    const vb = svg.match(/viewBox="([^"]+)"/)[1].split(" ").map(Number);
    maps[world] = { vb, svg: Buffer.from(svg).toString("base64") };
  }
  rmSync(tmp, { recursive: true, force: true });
}

const t0 = Math.max(from, segments.length ? segments[0].t0 : 0), t1 = Math.min(to, run.t1);
const data = { title: `${segments.map((s) => s.world).filter((w, i, a) => a.indexOf(w) === i).join(", ")} (${file})`, playerName: run.playerName, t0, t1, segments, objects, events, player, paths, clocks, maps };
// The data goes into a script tag: "</" must not close it.
const json = JSON.stringify(data).replace(/<\//g, "<\\/");
const html = readFileSync(join(HERE, "viewer.html"), "utf8").replace("/*DATA*/", () => `const DATA = ${json};`);
writeFileSync(out, html);
console.log(`${out}: ${(html.length / 1048576).toFixed(1)} MB, ${segments.length} segments, ${objects.length} objects, ${events.length} events, maps: ${Object.keys(maps).join(", ") || "none"}`);
