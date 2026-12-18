#!/usr/bin/env node
// Answers questions about a run recording (LT_RECORD) in text, for agents. docs/test-bot.md "Run recorder".
//
// usage: replay.mjs <run.rec> <query> [args] [options]
//   summary                         worlds, loads, commands, failures, deaths, damage to the player by source
//   events [--from t] [--to t] [--kind k,..] [--grep re]   the timeline (bot lines, decisions, damage, deaths, driver lines);
//                                   --kind msg for the level messages, --kind drv for all the driver lines
//   at <t> [--radius r] [--kind k,..] [--all]   the state of the objects at t, nearest to the player first
//   obj <name|seg:id> [--from t] [--to t] [--every s]  the history of an object: spawn, changes, removal
//   path <t1> <t2>                  the walked path, the planned paths and the decisions between t1 and t2
//   dmg [--to name] [--by name] [--from t] [--to-t t]   each damage with the source, its position and its state
//   deaths [--last n]               each death of the player or an AI, with the last hits and the bot command
//   fails [--after-load]            the failed commands with the player state and the enemies near it;
//                                   --after-load: only the first failure after each load
//   near <x> <z> <r> [--kind k,..] [--from t] [--to t]  the objects that came within r of the point, and when
//   seen <name> [--from t] [--to t]  when the AI targeted and saw the player (state, goal, target, sight)
//   cmd <id>                        everything that happened during a bot command
// A time t is game seconds of the run (the "T+" of the output), gt:<s> (the bot time of bot.cmd.log, gt:<s>@<seg>
// in a later segment), t:<ms> (the steady time) or a command id (its start). The second time of a range can be +<s>.
import { readRecording, parseTime, rgAt, objectsAt, stateAt, playerAt, commandAt, findObjects, segAt, dist2 } from "./rec.mjs";

const argv = process.argv.slice(2);
const opts = {}, pos = [];
for (let i = 0; i < argv.length; i++) {
  if (argv[i] === "--all" || argv[i] === "--after-load") opts[argv[i].slice(2)] = true;
  else if (argv[i].startsWith("--")) opts[argv[i].slice(2)] = argv[++i];
  else pos.push(argv[i]);
}
const [file, query, ...args] = pos;
if (!file || !query) {
  console.error("usage: replay.mjs <run.rec> summary|events|at|obj|path|dmg|deaths|fails|near|seen|cmd ... (see the header of this file)");
  process.exit(2);
}
const run = await readRecording(file);
const T = (t) => `T+${rgAt(run, t).toFixed(1)}`;
const P = (p) => (p ? `(${p[0]} ${p[1]} ${p[2]})` : "(?)");
const kinds = opts.kind ? new Set(opts.kind.split(",")) : null;
const range = () => {
  const from = opts.from !== undefined ? parseTime(run, opts.from) : -Infinity;
  const to = opts.to !== undefined ? parseTime(run, opts.to, from) : Infinity;
  return [from, to];
};
const segName = (i) => `seg ${i} ${run.segments[i]?.world ?? "-"}`;

function describe(ob, s, pl) {
  let x = `${ob.name || "-"} [${ob.kind} ${ob.cls}${ob.spawn.tpl ? " " + ob.spawn.tpl : ""}] at ${P(s.p)}`;
  if (pl?.p && s.p) x += ` d ${Math.round(dist2(s.p, pl.p))}`;
  if (s.hp !== undefined) x += ` hp ${s.hp}${ob.spawn.mhp ? "/" + ob.spawn.mhp : ""}`;
  if (s.ar) x += ` armor ${s.ar}`;
  if (ob.spawn.al) x += ` ${ob.spawn.al}`;
  if (s.st) x += ` state ${s.st}`;
  if (s.g) x += ` goal ${s.g}`;
  if (s.tg) x += ` target ${s.tg}${s.tv ? (s.tv & 1 ? " (sees it)" : " (weapon line)") : ""}`;
  if (s.w) x += ` weapon ${s.w}`;
  if (s.vis === 0) x += " hidden";
  if (ob.spawn.on === 0 && s.on === undefined) x += " inactive";
  if (s.gv) x += ` gives ${s.gv[0]} hp ${s.gv[1]} energy`;
  if (ob.spawn.nt) x += ` node ${ob.spawn.nt}`;
  if (ob.spawn.fr) x += ` from ${ob.spawn.fr} ${ob.spawn.w}`;
  return x;
}

function playerLine(t) {
  const pl = playerAt(run, t);
  return `player ${P(pl.p)} yaw ${pl.y} hp ${pl.hp}/${pl.mhp} energy ${pl.en}/${pl.men} ${pl.w || ""}${pl.dead ? " DEAD" : ""}`;
}

function eventText(o) {
  switch (o.k) {
    case "bot": return `${o.id} ${o.ph} ${o.x}`;
    case "dec": { const { k, t, gt, id, d, seg, _n, ...f } = o; return `${id} DECISION ${d} ${JSON.stringify(f)}`; }
    case "dmg": return `DAMAGE ${o.vn} <- ${o.an} ${P(o.ap)} ${o.tn} ${o.fin}${o.n ? ` in ${o.n} hits` : ""} (raw ${o.raw}, hp ${o.hp} before)${o.vp && o.ap ? ` at ${Math.round(dist2(o.vp, o.ap))}` : ""}`;
    case "death": return `DEATH ${o.n} at ${P(o.p)} by ${o.by} ${o.ty}`;
    case "world": return `WORLD ${o.n}${o.same ? " (again: a load)" : ""}`;
    case "msg": return `msg ${o.from || "-"} -> ${o.to}: ${o.m}`;
    case "drv": return `driver ${o.x}`;
    case "path": return `${o.id} PATH ${o.mode} ${o.pts.length} points to ${P(o.goal)}${o.excl.length ? ` excluded ${o.excl.join(" ")}` : ""}: ${o.note}`;
    case "hit": return `projectile ${o.id} hit ${o.o} at ${P(o.p)}`;
    case "subs": return `subroutines ${o.s.join(", ")}`;
  }
  return JSON.stringify(o);
}

const out = (t, s) => console.log(`${T(t).padStart(9)} ${s}`);

switch (query) {
  case "summary": {
    const h = run.hdr;
    console.log(`recording ${file}: build ${h?.build}, ${h?.hz} Hz, ${run.lines.length} lines (${run.bad} bad), ${(rgAt(run, run.t1) - rgAt(run, Math.max(0, run.t0))).toFixed(0)} game s, ${((run.t1 - Math.max(0, run.t0)) / 1000).toFixed(0)} real s`);
    for (const s of run.segments) console.log(`  ${segName(s.i)} ${T(s.t0)}..${T(s.t1)}${s.same ? " (load)" : ""}, ${[...s.ids.values()].length} objects, ${s.map?.vols.length ?? 0} AI volumes`);
    const bots = run.events.filter((o) => o.k === "bot");
    const fails = bots.filter((o) => o.ph === "fail");
    console.log(`commands ${bots.filter((o) => o.ph === "start").length}, failed ${fails.length}`);
    for (const f of fails.slice(0, 30)) out(f.t, `${f.id} fail ${f.x.slice(0, 160)}`);
    for (const d of run.events.filter((o) => o.k === "death")) out(d.t, `death ${d.n} by ${d.by} ${d.ty}`);
    const by = {};
    for (const d of run.events.filter((o) => o.k === "dmg" && o.vn === run.playerName)) by[`${d.an} ${d.tn}`] = (by[`${d.an} ${d.tn}`] ?? 0) + d.fin;
    console.log("damage to the player: " + (Object.entries(by).sort((a, b) => b[1] - a[1]).map(([k, v]) => `${k} ${v.toFixed(0)}`).join(", ") || "none"));
    for (const d of run.events.filter((o) => o.k === "drv" && /retry|RESULT|checkpoint/.test(o.x))) out(d.t, d.x);
    break;
  }
  case "events": {
    const [from, to] = range();
    const re = opts.grep ? new RegExp(opts.grep, "i") : null;
    for (const o of run.events) {
      if (o.t < from || o.t > to || (kinds && !kinds.has(o.k))) continue;
      if (!kinds && o.k === "msg" && !re) continue;
      // The driver repeats each command with its result: the bot lines have it already.
      if (!kinds && o.k === "drv" && /^\[[\d.]+\] s\d+ /.test(o.x)) continue;
      const s = eventText(o);
      if (re && !re.test(s)) continue;
      out(o.t, s);
    }
    break;
  }
  case "at": {
    const t = parseTime(run, args[0]);
    const pl = playerAt(run, t);
    const cmd = commandAt(run, t);
    console.log(`${T(t)} ${segName(segAt(run, t))}, bot gt ${pl.gt ?? "?"}; ${playerLine(t)}; command ${cmd ? `${cmd.id} ${cmd.x}` : "none"}`);
    const r = opts.radius ? Number(opts.radius) : Infinity;
    const def = new Set(["ai", "char", "proj", "pickup", "door", "prop", "player"]);
    const rows = objectsAt(run, t).filter(({ ob, s }) => (kinds ? kinds.has(ob.kind) : opts.all || def.has(ob.kind)) && (!pl.p || !s.p || dist2(s.p, pl.p) <= r));
    rows.sort((a, b) => (pl.p && a.s.p && b.s.p ? dist2(a.s.p, pl.p) - dist2(b.s.p, pl.p) : 0));
    for (const { ob, s } of rows) console.log("  " + describe(ob, s, pl));
    break;
  }
  case "obj": {
    const [from, to] = range();
    const every = opts.every ? Number(opts.every) * 1000 : 0;
    for (const ob of findObjects(run, args[0])) {
      console.log(`${ob.key} ${ob.name} [${ob.kind} ${ob.cls}] ${segName(ob.seg)} ${T(ob.t0)}..${T(ob.t1)}`);
      let last = -Infinity;
      const acc = {};
      for (const d of ob.deltas) {
        Object.assign(acc, d);
        if (d.t < from || d.t > to) continue;
        const keys = Object.keys(d).filter((k) => k !== "t");
        if (keys.length === 1 && keys[0] === "p" && d.t - last < every) continue;
        last = d.t;
        out(d.t, `  ${keys.map((k) => `${k}=${JSON.stringify(d[k])}`).join(" ")}`);
      }
      for (const o of run.events.filter((e) => e.k === "death" && e.seg === ob.seg && e.id === ob.id)) out(o.t, `  DEATH by ${o.by} ${o.ty}`);
    }
    break;
  }
  case "path": {
    const from = parseTime(run, args[0]), to = parseTime(run, args[1], from);
    console.log(`walked (each 0.5 s or 64 units):`);
    let lastT = -Infinity, lastP = null;
    for (const o of run.player) {
      if (o.t < from || o.t > to || !o.p) continue;
      if (o.t - lastT < 500 && lastP && dist2(o.p, lastP) < 64) continue;
      lastT = o.t; lastP = o.p;
      out(o.t, `  ${P(o.p)}${o.hp !== undefined ? ` hp ${o.hp}` : ""}`);
    }
    for (const o of run.events) {
      if (o.t < from || o.t > to) continue;
      if (o.k === "path") { out(o.t, eventText(o)); console.log("            " + o.pts.map((p) => `${p[3] !== "m" ? p[3] + " " : ""}(${p[0]} ${p[1]} ${p[2]})`).join(" ")); }
      else if (o.k === "dec" || (o.k === "bot" && (o.ph !== "info" || /replan|fallback|path failure|no progress|stall|blocks the way|exclude/i.test(o.x)))) out(o.t, eventText(o));
    }
    break;
  }
  case "dmg": {
    const [from] = range();
    const to = opts["to-t"] !== undefined ? parseTime(run, opts["to-t"], from) : Infinity;
    const victim = opts.to ?? run.playerName;
    let total = 0;
    for (const o of run.events) {
      if (o.k !== "dmg" || o.t < from || o.t > to) continue;
      if (victim !== "all" && o.vn !== victim) continue;
      if (opts.by && !new RegExp(opts.by, "i").test(o.an)) continue;
      total += o.fin;
      const src = run.segments[o.seg]?.ids.get(o.a);
      const s = src ? stateAt(src, o.t) : null;
      out(o.t, `${o.vn} ${P(o.vp)} <- ${o.an} ${P(o.ap)} at ${Math.round(dist2(o.vp, o.ap))}: ${o.tn} ${o.fin.toFixed(1)}${o.n ? ` in ${o.n} hits` : ""} (raw ${o.raw}, hp ${o.hp} -> ${(o.hp - o.fin).toFixed(0)})${s?.st ? ` | ${o.an} state ${s.st} goal ${s.g} weapon ${s.w}` : ""} | ${commandAt(run, o.t)?.id ?? "-"}`);
    }
    console.log(`total ${total.toFixed(0)}`);
    break;
  }
  case "deaths": {
    const n = Number(opts.last ?? 6);
    for (const d of run.events.filter((o) => o.k === "death")) {
      const cmd = commandAt(run, d.t);
      out(d.t, `DEATH ${d.n} at ${P(d.p)} by ${d.by} ${d.ty}; command ${cmd ? `${cmd.id} ${cmd.x.slice(0, 100)}` : "-"}`);
      const hits = run.events.filter((o) => o.k === "dmg" && o.vn === d.n && o.seg === d.seg && o.t <= d.t && o.t > d.t - 15000).slice(-n);
      for (const h of hits) out(h.t, `   hit by ${h.an} ${P(h.ap)} at ${Math.round(dist2(h.vp, h.ap))} ${h.tn} ${h.fin.toFixed(0)} (hp ${h.hp.toFixed(0)})`);
      if (d.n === run.playerName) {
        const near = objectsAt(run, d.t - 1).filter(({ ob, s }) => ob.kind === "ai" && ob.spawn.al === "bad" && s.p && d.p && dist2(s.p, d.p) < 2500 && s.hp > 0);
        for (const { ob, s } of near) console.log("            near: " + describe(ob, s, { p: d.p }));
      }
    }
    break;
  }
  case "fails": {
    let afterLoad = !opts["after-load"];
    for (const o of run.events) {
      if (o.k === "bot" && o.ph === "start" && /^(load|quickload) /.test(o.x)) { afterLoad = true; if (opts["after-load"]) out(o.t, `${o.id} ${o.x}`); continue; }
      if (o.k !== "bot" || o.ph !== "fail" || !afterLoad) continue;
      if (opts["after-load"]) afterLoad = false;
      const start = run.events.find((e) => e.k === "bot" && e.id === o.id && e.ph === "start");
      out(o.t, `${o.id} FAIL ${start ? start.x.slice(0, 100) : ""}: ${o.x.slice(0, 200)}`);
      console.log(`            ${playerLine(o.t)}`);
      const pl = playerAt(run, o.t);
      const near = objectsAt(run, o.t).filter(({ ob, s }) => ob.kind === "ai" && s.p && pl.p && dist2(s.p, pl.p) < 1500 && s.hp > 0);
      for (const { ob, s } of near) console.log("            " + describe(ob, s, pl));
    }
    break;
  }
  case "near": {
    const [x, z, r] = args.map(Number);
    const [from, to] = range();
    for (const ob of run.objects.values()) {
      if (kinds && !kinds.has(ob.kind)) continue;
      if (!kinds && ["node", "trigger", "wm"].includes(ob.kind)) continue;
      let inside = false, enter = null, best = Infinity;
      const acc = {};
      const flush = (t) => { if (enter !== null) out(enter, `${ob.name} [${ob.kind}] within ${r} until ${T(t)}, nearest ${Math.round(best)}`); enter = null; best = Infinity; };
      for (const d of ob.deltas) {
        Object.assign(acc, d);
        if (d.t < from || d.t > to || !acc.p) continue;
        const dd = Math.hypot(acc.p[0] - x, acc.p[2] - z);
        if (dd <= r) { if (!inside) { inside = true; enter = d.t; } best = Math.min(best, dd); }
        else if (inside) { inside = false; flush(d.t); }
      }
      if (inside) flush(Math.min(ob.t1, to));
    }
    if (!kinds || kinds.has("player")) {
      let inside = false, enter = null;
      for (const o of run.player) {
        if (!o.p || o.t < from || o.t > to) continue;
        const dd = Math.hypot(o.p[0] - x, o.p[2] - z);
        if (dd <= r && !inside) { inside = true; enter = o.t; }
        else if (dd > r && inside) { inside = false; out(enter, `player (client) within ${r} until ${T(o.t)}`); }
      }
      if (inside) out(enter, `player (client) within ${r} to the end`);
    }
    break;
  }
  case "seen": {
    const [from, to] = range();
    for (const ob of findObjects(run, args[0])) {
      console.log(`${ob.key} ${ob.name} ${segName(ob.seg)}`);
      const acc = {};
      let last = "";
      for (const d of ob.deltas) {
        Object.assign(acc, d);
        if (d.t < from || d.t > to) continue;
        const s = `state ${acc.st} goal ${acc.g || "-"} target ${acc.tg || "-"} sight ${acc.tv & 1 ? "eye" : "-"}${acc.tv & 2 ? "+weapon" : ""} at ${P(acc.p)}`;
        if (s !== last) { out(d.t, "  " + s); last = s; }
      }
    }
    break;
  }
  case "cmd": {
    const id = args[0];
    const start = run.events.find((o) => o.k === "bot" && o.id === id && o.ph === "start");
    if (!start) { console.error(`no command ${id}`); process.exit(1); }
    const end = run.events.find((o) => o.k === "bot" && o.id === id && (o.ph === "ok" || o.ph === "fail") && o.t >= start.t);
    const t1 = end ? end.t : run.t1;
    console.log(`${id}: ${start.x}\n  start ${playerLine(start.t)}\n  end   ${playerLine(t1)}`);
    for (const o of run.events) if (o.t >= start.t && o.t <= t1 && o.k !== "msg") out(o.t, eventText(o));
    break;
  }
  default:
    console.error(`unknown query ${query}`);
    process.exit(2);
}
