// Reads a run recording (LT_RECORD, docs/test-bot.md "Run recorder") for replay.mjs and replay-build.mjs.
// The two modules of the game write in chunks, so the reader sorts the lines by time. A line that is not valid JSON
// (a cut last line after a crash) is skipped and counted.
import { createReadStream } from "node:fs";
import { createInterface } from "node:readline";

export async function readRecording(file) {
  const lines = [];
  let bad = 0, n = 0;
  const rl = createInterface({ input: createReadStream(file), crlfDelay: Infinity });
  for await (const l of rl) {
    if (!l) continue;
    try { const o = JSON.parse(l); o._n = n++; lines.push(o); } catch { bad++; }
  }
  return buildRun(lines, bad);
}

// The kinds that the server writes. They belong to the segment of the last "world" line.
const SERVER = new Set(["sp", "u", "rm", "map", "dmg", "death", "hit", "msg", "clk"]);

export function buildRun(lines, bad = 0) {
  const hdr = lines.find((o) => o.k === "hdr");
  for (const o of lines) if (o.k === "drv") o.t = hdr ? o.w - hdr.wall : 0;
  lines.sort((a, b) => a.t - b.t || a._n - b._n);
  const run = { hdr, bad, lines, segments: [], objects: new Map(), clocks: [], events: [], paths: [], player: [], decisions: [] };
  let seg = null;
  for (const o of lines) {
    if (o.k === "world") {
      seg = { i: run.segments.length, world: o.n.replace(/\\/g, "/").replace(/^.*\//, "").toLowerCase(), path: o.n, t0: o.t, t1: o.t, same: !!o.same, map: null, ids: new Map() };
      run.segments.push(seg);
    }
    if (o.k === "clk") run.clocks.push([o.t, o.rg, o.gt]);
    if (SERVER.has(o.k) && seg) o.seg = seg.i;
    else o.seg = segAt(run, o.t);
    switch (o.k) {
      case "map": if (seg) seg.map = o; break;
      case "sp": {
        if (!seg) break;
        const key = `${seg.i}:${o.id}`;
        const ob = { key, seg: seg.i, id: o.id, kind: o.kd, cls: o.c, name: o.n, dims: o.d, spawn: o, t0: o.t, t1: null, deltas: [{ t: o.t, ...fieldsOf(o) }] };
        run.objects.set(key, ob);
        seg.ids.set(o.id, ob);
        break;
      }
      case "u": { const ob = seg?.ids.get(o.id); if (ob) ob.deltas.push({ t: o.t, ...fieldsOf(o) }); break; }
      case "rm": { const ob = seg?.ids.get(o.id); if (ob && ob.t1 === null) ob.t1 = o.t; break; }
      case "pl": run.player.push(o); break;
      case "path": run.paths.push(o); break;
      case "dec": run.decisions.push(o); break;
    }
    if (EVENT.has(o.k)) run.events.push(o);
  }
  run.t0 = lines.length ? Math.min(0, lines[0].t) : 0;
  run.t1 = lines.length ? lines[lines.length - 1].t : 0;
  // A segment lasts to the next world line, the last one to the end of the run. Its end ends its objects.
  run.segments.forEach((s, i) => (s.t1 = i + 1 < run.segments.length ? run.segments[i + 1].t0 : run.t1));
  for (const ob of run.objects.values()) if (ob.t1 === null) ob.t1 = run.segments[ob.seg].t1;
  run.playerName = findPlayer(run);
  return run;
}

const EVENT = new Set(["bot", "dec", "dmg", "death", "world", "msg", "drv", "path", "hit", "subs"]);

function fieldsOf(o) {
  const f = {};
  for (const k of ["p", "y", "hp", "ar", "st", "g", "tg", "tv", "w", "vis", "sol", "gv", "on"]) if (o[k] !== undefined) f[k] = o[k];
  return f;
}

function findPlayer(run) {
  for (const ob of run.objects.values()) if (ob.kind === "player") return ob.name;
  return "Player";
}

export function segAt(run, t) {
  let s = 0;
  for (let i = 0; i < run.segments.length; i++) if (run.segments[i].t0 <= t) s = i;
  return s;
}

// The game seconds of the run at the steady time t: the "clk" lines map one to the other.
export function rgAt(run, t) {
  const c = run.clocks;
  if (!c.length) return t / 1000;
  let lo = 0, hi = c.length - 1;
  if (t <= c[0][0]) return (c[0][1] - (c[0][0] - t)) / 1000;
  if (t >= c[hi][0]) return (c[hi][1] + (t - c[hi][0])) / 1000;
  while (hi - lo > 1) { const m = (lo + hi) >> 1; if (c[m][0] <= t) lo = m; else hi = m; }
  const [ta, ra] = c[lo], [tb, rb] = c[hi];
  return (ra + ((t - ta) / Math.max(1, tb - ta)) * (rb - ra)) / 1000;
}

export function tAtRg(run, rg) {
  const c = run.clocks, ms = rg * 1000;
  if (!c.length) return ms;
  if (ms <= c[0][1]) return c[0][0] - (c[0][1] - ms);
  for (let i = 1; i < c.length; i++) {
    if (c[i][1] >= ms) { const [ta, ra] = c[i - 1], [tb, rb] = c[i]; return ta + ((ms - ra) / Math.max(1, rb - ra)) * (tb - ta); }
  }
  return c[c.length - 1][0] + (ms - c[c.length - 1][1]);
}

// A time argument: a number of game seconds of the run; "gt:<s>" the bot time of bot.cmd.log (the first match, or
// "gt:<s>@<segment>"); "t:<ms>" the steady time; "<id>" (for example s15) the start of that bot command; "+<s>" after the
// time before (for the second time of a range).
export function parseTime(run, spec, base = null) {
  if (spec === undefined || spec === null) return null;
  spec = String(spec);
  if (spec.startsWith("+") && base !== null) return tAtRg(run, rgAt(run, base) + Number(spec.slice(1)));
  let m;
  if ((m = spec.match(/^t:(-?\d+)$/))) return Number(m[1]);
  if ((m = spec.match(/^gt:([\d.]+)(?:@(\d+))?$/))) {
    const gt = Number(m[1]), seg = m[2] === undefined ? null : Number(m[2]);
    let best = null;
    for (const o of run.lines) {
      if (o.gt === undefined || (seg !== null && o.seg !== seg)) continue;
      if (Math.abs(o.gt - gt) < 0.06 || (best && best.gt < gt && o.gt > gt)) return o.t;
      if (o.gt <= gt) best = o;
    }
    if (best) return best.t;
    throw new Error(`no line at bot time ${spec}`);
  }
  if (/^-?[\d.]+$/.test(spec)) return tAtRg(run, Number(spec));
  const start = run.lines.find((o) => o.k === "bot" && o.id === spec && o.ph === "start");
  if (start) return start.t;
  throw new Error(`time "${spec}": give game seconds, gt:<s>, t:<ms> or a command id`);
}

// The fields of an object at time t (the fold of its deltas), or null if it does not exist then.
export function stateAt(ob, t) {
  if (t < ob.t0 || t > ob.t1) return null;
  const s = {};
  for (const d of ob.deltas) { if (d.t > t) break; Object.assign(s, d); }
  return s;
}

export function playerAt(run, t) {
  const s = {};
  for (const o of run.player) { if (o.t > t) break; Object.assign(s, o); }
  return s;
}

export function objectsAt(run, t) {
  const seg = segAt(run, t), out = [];
  for (const ob of run.objects.values()) {
    if (ob.seg !== seg) continue;
    const s = stateAt(ob, t);
    if (s) out.push({ ob, s });
  }
  return out;
}

// The bot command that runs at time t.
export function commandAt(run, t) {
  let cur = null;
  for (const o of run.events) {
    if (o.t > t) break;
    if (o.k !== "bot") continue;
    if (o.ph === "start") cur = o;
    else if ((o.ph === "ok" || o.ph === "fail") && cur && cur.id === o.id) cur = null;
  }
  return cur;
}

export function findObjects(run, query) {
  const out = [];
  const re = new RegExp(`^${query.replace(/[.+^${}()|[\]\\]/g, "\\$&").replace(/\*/g, ".*")}$`, "i");
  for (const ob of run.objects.values()) if (re.test(ob.name) || String(ob.key) === query) out.push(ob);
  return out;
}

export const dist2 = (a, b) => Math.hypot(a[0] - b[0], a[2] - b[2]);
