// Draws a top-down map (SVG) of retail worlds from the player's game data. It writes outside the repository.
// Usage: node ltworld-map.mjs --out <dir> [--game <dir>] <world>... | --all
//        node ltworld-map.mjs --legend (prints the legend as JSON)
// A world is a short name (m02-03) or a world path. --all draws every RetailSinglePlayer world except the *cin worlds.
// It prints one JSON object per world: { id, map, size, bounds, heights, counts, markers, ... }, or { id, map: null, error }.
import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { defaultGameDir, findRetailWorld, listRez, REZ_ORDER } from "./rez.mjs";
import { readWorld } from "./ltworld-read.mjs";

const SURF_SOLID = 1 << 0, SURF_NONEXISTENT = 1 << 1, SURF_INVISIBLE = 1 << 2, SURF_SKY = 1 << 4;
const FLOOR_MIN_NY = 0.7;
const WALL_MAX_NY = 0.3;
const MIN_FLOOR_AREA = 16 * 16;
const MIN_WALL_LENGTH = 32;
const MIN_WALL_HEIGHT = 40;
const MAX_BYTES = 400 * 1024;
// Below this count of visible floors, the world keeps its floor only in the render data (for example m11-01).
// The map then also draws the invisible solid floors of the physics data.
// A test on the floor support does not work as the trigger: in m05-03 it picks a big invisible slab over the level.
const MIN_VISIBLE_FLOORS = 200;
// A drawn floor holds a point if it is at most this far below or above the point. The output reports the share of
// AI volumes that a drawn floor holds, as a check of the map.
const SUPPORT_BELOW = 256, SUPPORT_ABOVE = 64;
// Floors and walls further than this above or below the AI volumes and the markers are decor, for example a backdrop slab.
const PLAY_HEIGHT_MARGIN = 2048;

// Floors are a teal ramp, light for low and dark for high. Each colour has contrast on white and on near-black.
const FLOOR_RAMP = ["#6cc9bf", "#61bcb3", "#55afa6", "#4aa29a", "#3f968e", "#348982", "#287c75", "#1d6f69"];
const WALL_COLOR = "#8a8f98";
const AI_VOLUME_COLOR = "#a77bca";
const LEGEND = {
  floor: { color: FLOOR_RAMP, label: "Sol praticable, du plus bas (clair) au plus haut (foncé)" },
  wall: { color: WALL_COLOR, label: "Murs" },
  aiVolume: { color: AI_VOLUME_COLOR, label: "Volumes de l'IA (AIVolume)" },
  start: { color: "#16a34a", shape: "triangle", tag: "D", label: "Départ du joueur (GameStartPoint)" },
  exit: { color: "#dc2626", shape: "square", tag: "S", label: "Sortie ou changement de niveau (ExitTrigger)" },
  switch: { color: "#d97706", shape: "diamond", tag: "I", label: "Interrupteur (SlidingSwitch, RotatingSwitch)" },
  archiveBin: { color: "#2563eb", shape: "circle", tag: "A", label: "Archive bin" },
  permission: { color: "#7c3aed", shape: "circle", tag: "P", label: "Archive bin avec un permission set" },
  ioNode: { color: "#db2777", shape: "circle", tag: "N", label: "I/O node (IONode)" },
  lightCycle: { color: "#ea580c", shape: "triangle", tag: "C", label: "Light cycle de l'IA (AILightCycle)" },
};

const args = process.argv.slice(2);
const opt = (name, def) => { const i = args.indexOf(name); if (i < 0) return def; const v = args[i + 1]; args.splice(i, 2); return v; };
const outDir = opt("--out");
const gameDir = opt("--game", defaultGameDir());
const all = args.includes("--all");

function retailWorldIds() {
  const ids = new Set();
  for (const name of REZ_ORDER) {
    let entries;
    try { entries = listRez(join(gameDir, name)); } catch { continue; }
    for (const e of entries) {
      const m = /^WORLDS\/RETAILSINGLEPLAYER\/(M\d\d-\d\d(CIN)?)\.DAT$/.exec(e.path);
      if (m) ids.add(m[1].toLowerCase());
    }
  }
  return [...ids].sort();
}

const props = (o) => Object.fromEntries(Object.entries(o.props).map(([k, p]) => [k, p.v]));

function polyArea2D(pts) {
  let a = 0;
  for (let i = 0; i < pts.length; i++) { const [x1, , z1] = pts[i], [x2, , z2] = pts[(i + 1) % pts.length]; a += x1 * z2 - x2 * z1; }
  return a / 2;
}

function drawableModels(w) {
  const skyNames = new Set(w.objects.filter((o) => o.cls === "SkyPointer").map((o) => props(o).SkyObjectName));
  return w.models.filter((m) => m.flags !== 2 || !(skyNames.has(m.name) || /sky|occluder|endlessfall|blocker/i.test(m.name)));
}

function drawnSolid(m, p, withInvisible) {
  const s = m.surfaces[p.surface];
  // The retail physics data keeps floors with SURF_NONEXISTENT and without SURF_SOLID, for example the light cycle
  // grids of m05-03 and the bridges of m09-02. The map draws them.
  if (!(s.flags & (SURF_SOLID | SURF_NONEXISTENT)) || s.flags & SURF_SKY) return false;
  if (!withInvisible && s.flags & SURF_INVISIBLE) return false;
  // Sprite textures are effects drawn on a surface, for example a pulsing crack or a noise floor.
  return !(withInvisible ? /blocker|occluder|sky|\.spr$/i : /invisible|blocker|occluder|sky|\.spr$/i).test(m.textures[s.texture] ?? "");
}

// The frame of the map: the floors, cut to the AI volumes and the markers with a margin.
// A few long decor polygons (for example the rail of m04-01) then do not shrink the level.
function frameBox(w, floors, markers) {
  let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
  for (const f of floors) for (const [x, , z] of f.pts) { minX = Math.min(minX, x); maxX = Math.max(maxX, x); minY = Math.min(minY, -z); maxY = Math.max(maxY, -z); }
  const pos = w.objects.filter((o) => (o.cls.startsWith("AIVolume") || markerKind(o)) && o.props.Pos).map((o) => o.props.Pos.v);
  if (pos.length) {
    const px = pos.map((p) => p[0]), py = pos.map((p) => -p[2]);
    const [pMinX, pMaxX, pMinY, pMaxY] = [Math.min(...px), Math.max(...px), Math.min(...py), Math.max(...py)];
    const margin = Math.max(4096, 0.25 * Math.max(pMaxX - pMinX, pMaxY - pMinY));
    minX = Math.max(minX, pMinX - margin); maxX = Math.min(maxX, pMaxX + margin);
    minY = Math.max(minY, pMinY - margin); maxY = Math.min(maxY, pMaxY + margin);
  }
  for (const m of markers) { minX = Math.min(minX, m.x); maxX = Math.max(maxX, m.x); minY = Math.min(minY, m.y); maxY = Math.max(maxY, m.y); }
  return { minX, minY, maxX, maxY };
}

function playHeights(w) {
  const ys = w.objects.filter((o) => (o.cls.startsWith("AIVolume") || markerKind(o)) && o.props.Pos).map((o) => o.props.Pos.v[1]);
  if (!ys.length) return [-Infinity, Infinity];
  return [Math.min(...ys) - PLAY_HEIGHT_MARGIN, Math.max(...ys) + PLAY_HEIGHT_MARGIN];
}

function collectGeometry(w, withInvisible) {
  const floors = [], walls = [];
  const [yLo, yHi] = playHeights(w);
  for (const m of drawableModels(w)) {
    for (const p of m.polies) {
      if (p.verts.length < 3 || !drawnSolid(m, p, withInvisible)) continue;
      const ny = m.planes[p.plane][1];
      const pts = p.verts.map((i) => m.points[i]);
      if (ny > FLOOR_MIN_NY) {
        const area = Math.abs(polyArea2D(pts));
        if (area < MIN_FLOOR_AREA) continue;
        const y = pts.reduce((s, q) => s + q[1], 0) / pts.length;
        if (y < yLo || y > yHi) continue;
        const ys = pts.map((q) => q[1]);
        floors.push({ key: `${w.models.indexOf(m)}`, verts: p.verts, pts, y, area, yMin: Math.min(...ys), yMax: Math.max(...ys) });
      } else if (Math.abs(ny) < WALL_MAX_NY) {
        const ys = pts.map((q) => q[1]);
        if (Math.max(...ys) - Math.min(...ys) < MIN_WALL_HEIGHT || Math.max(...ys) < yLo || Math.min(...ys) > yHi) continue;
        walls.push(pts);
      }
    }
  }
  return { floors, walls };
}

// Height bands from the area-weighted quantiles of the floor heights.
function heightBands(floors, n) {
  const sorted = [...floors].sort((a, b) => a.y - b.y);
  const total = sorted.reduce((s, f) => s + f.area, 0);
  const cuts = [];
  let acc = 0, k = 1;
  for (const f of sorted) {
    acc += f.area;
    while (k < n && acc >= (total * k) / n) { cuts.push(f.y); k++; }
  }
  const uniq = [...new Set(cuts.map((c) => Math.round(c)))];
  const lo = sorted.length ? Math.round(sorted[0].y) : 0, hi = sorted.length ? Math.round(sorted.at(-1).y) : 0;
  const edges = [lo, ...uniq.filter((c) => c > lo && c < hi), hi];
  return edges;
}

const bandOf = (edges, y) => { let b = 0; while (b < edges.length - 2 && y >= edges[b + 1]) b++; return b; };

// The union of polygons that share point indices: opposite edges cancel, the others chain into loops.
// With the nonzero fill rule the loops fill exactly the union, also where T-junctions leave edges inside.
function unionLoops(polys, points) {
  const edges = new Map();
  const add = (a, b) => {
    const rev = `${b},${a}`;
    if (edges.has(rev)) { const n = edges.get(rev) - 1; if (n) edges.set(rev, n); else edges.delete(rev); return; }
    const k = `${a},${b}`;
    edges.set(k, (edges.get(k) ?? 0) + 1);
  };
  for (const p of polys) for (let i = 0; i < p.length; i++) add(p[i], p[(i + 1) % p.length]);
  const out = new Map();
  for (const [k, n] of edges) {
    const [a, b] = k.split(",").map(Number);
    for (let i = 0; i < n; i++) { if (!out.has(a)) out.set(a, []); out.get(a).push(b); }
  }
  const loops = [];
  for (const start of [...out.keys()]) {
    while (out.get(start)?.length) {
      const loop = [start];
      let cur = out.get(start).pop();
      while (cur !== start) {
        loop.push(cur);
        const nx = out.get(cur);
        if (!nx?.length) break;
        cur = nx.pop();
      }
      loops.push(loop.map((i) => points[i]));
    }
  }
  return loops;
}

function simplifyLoop(pts) {
  const q = [];
  for (const [x, , z] of pts) {
    const p = [Math.round(x), Math.round(-z)];
    if (!q.length || q.at(-1)[0] !== p[0] || q.at(-1)[1] !== p[1]) q.push(p);
  }
  while (q.length > 1 && q[0][0] === q.at(-1)[0] && q[0][1] === q.at(-1)[1]) q.pop();
  let changed = true;
  while (changed && q.length > 2) {
    changed = false;
    for (let i = 0; i < q.length && q.length > 2; i++) {
      const a = q[(i + q.length - 1) % q.length], b = q[i], c = q[(i + 1) % q.length];
      const cross = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]);
      if (Math.abs(cross) <= 0.5 * Math.hypot(c[0] - a[0], c[1] - a[1])) { q.splice(i, 1); changed = true; i--; }
    }
  }
  return q.length >= 3 ? q : null;
}

function pathData(loops) {
  let d = "";
  for (const q of loops) {
    d += `M${q[0][0]} ${q[0][1]}`;
    for (let i = 1; i < q.length; i++) {
      const dx = q[i][0] - q[i - 1][0], dy = q[i][1] - q[i - 1][1];
      d += dx === 0 ? `v${dy}` : dy === 0 ? `h${dx}` : `l${dx} ${dy}`;
    }
    d += "z";
  }
  return d;
}

// Walls become 2D segments. Collinear segments on one line merge into intervals.
function wallSegments(walls, minLength) {
  const lines = new Map();
  for (const pts of walls) {
    const xs = pts.map((p) => [p[0], -p[2]]);
    let best = null, len = 0;
    for (let i = 0; i < xs.length; i++) for (let j = i + 1; j < xs.length; j++) {
      const l = Math.hypot(xs[j][0] - xs[i][0], xs[j][1] - xs[i][1]);
      if (l > len) { len = l; best = [xs[i], xs[j]]; }
    }
    if (len < minLength) continue;
    let [a, b] = best;
    let ang = Math.atan2(b[1] - a[1], b[0] - a[0]);
    if (ang < 0) ang += Math.PI;
    if (ang >= Math.PI) ang -= Math.PI;
    const ux = Math.cos(ang), uy = Math.sin(ang);
    const off = -uy * a[0] + ux * a[1];
    const key = `${Math.round(ang * 180)},${Math.round(off / 4)}`;
    let t0 = ux * a[0] + uy * a[1], t1 = ux * b[0] + uy * b[1];
    if (t0 > t1) [t0, t1] = [t1, t0];
    if (!lines.has(key)) lines.set(key, { ux, uy, off, iv: [] });
    lines.get(key).iv.push([t0, t1]);
  }
  const segs = [];
  for (const { ux, uy, off, iv } of lines.values()) {
    iv.sort((p, q) => p[0] - q[0]);
    let cur = null;
    const flush = () => { if (cur && cur[1] - cur[0] >= minLength) segs.push([cur[0] * ux - off * uy, cur[0] * uy + off * ux, cur[1] * ux - off * uy, cur[1] * uy + off * ux].map(Math.round)); };
    for (const s of iv) {
      if (cur && s[0] <= cur[1] + 2) cur[1] = Math.max(cur[1], s[1]);
      else { flush(); cur = [...s]; }
    }
    flush();
  }
  return segs;
}

function markerKind(o) {
  const v = (k) => o.props[k]?.v;
  if (o.cls === "GameStartPoint") return "start";
  if (o.cls === "ExitTrigger" || v("TriggerType") === "Exit Trigger") return "exit";
  if ((o.cls === "SlidingSwitch" || o.cls === "RotatingSwitch") && v("PlayerActivate")) return "switch";
  if (o.cls === "ArchiveBin") return [1, 2, 3, 4, 5, 6].some((i) => v(`Type${i}`) === "Permission Set") ? "permission" : "archiveBin";
  if (o.cls === "IONode") return "ioNode";
  if (o.cls === "AILightCycle") return "lightCycle";
  return null;
}

function markersOf(w) {
  const out = [], n = {};
  for (const o of w.objects) {
    const kind = markerKind(o);
    if (!kind || !o.props.Pos) continue;
    const p = props(o);
    n[kind] = (n[kind] ?? 0) + 1;
    out.push({ kind, tag: `${LEGEND[kind].tag}${n[kind]}`, x: Math.round(p.Pos[0]), y: Math.round(-p.Pos[2]), h: Math.round(p.Pos[1]), label: p.Name });
  }
  return out;
}

function insidePolygon(pts, x, z) {
  let inside = false;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const [xi, , zi] = pts[i], [xj, , zj] = pts[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
}

const hasFloorUnder = (floors, [x, y, z]) =>
  floors.some((f) => f.yMax >= y - SUPPORT_BELOW && f.yMin <= y + SUPPORT_ABOVE && insidePolygon(f.pts, x, z));

// The AI volume centres and the player start: the points that must stand on a drawn floor.
function supportPoints(w) {
  return w.objects.filter((o) => (o.cls.startsWith("AIVolume") && o.props.Dims) || o.cls === "GameStartPoint").map((o) => ({ start: o.cls === "GameStartPoint", p: o.props.Pos.v }));
}

function floorSupport(floors, points) {
  const vols = points.filter((q) => !q.start);
  const held = vols.filter((q) => hasFloorUnder(floors, q.p)).length;
  const start = points.find((q) => q.start);
  return { share: vols.length ? held / vols.length : 1, held, volumes: vols.length, startOnFloor: start ? hasFloorUnder(floors, start.p) : null };
}

function aiVolumes(w) {
  return w.objects.filter((o) => o.cls.startsWith("AIVolume") && o.props.Dims).map((o) => {
    const p = props(o);
    return [Math.round(p.Pos[0] - p.Dims[0]), Math.round(-p.Pos[2] - p.Dims[2]), Math.round(2 * p.Dims[0]), Math.round(2 * p.Dims[2])];
  });
}

const esc = (s) => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/"/g, "&quot;");

function markerShape(m, r) {
  const { color, shape } = LEGEND[m.kind];
  const a = `fill="${color}" stroke="#ffffff" stroke-width="${r / 4}"`;
  const t = `<title>${esc(`${m.tag} ${m.kind} ${m.label} (y ${m.h})`)}</title>`;
  let shapeSvg;
  if (shape === "square") shapeSvg = `<rect x="${m.x - r}" y="${m.y - r}" width="${2 * r}" height="${2 * r}" ${a}>${t}</rect>`;
  else if (shape === "diamond") shapeSvg = `<path d="M${m.x} ${m.y - r}l${r} ${r}l${-r} ${r}l${-r} ${-r}z" ${a}>${t}</path>`;
  else if (shape === "triangle") shapeSvg = `<path d="M${m.x} ${m.y - r}l${r} ${2 * r}h${-2 * r}z" ${a}>${t}</path>`;
  else shapeSvg = `<circle cx="${m.x}" cy="${m.y}" r="${r}" ${a}>${t}</circle>`;
  return `${shapeSvg}<text x="${m.x + r * 1.3}" y="${m.y + r * 0.5}">${m.tag}</text>`;
}

function niceScale(span) {
  const target = span / 5;
  const pow = 10 ** Math.floor(Math.log10(target));
  for (const k of [5, 2, 1]) if (k * pow <= target) return k * pow;
  return pow;
}

function render(id, w, opts) {
  const points = supportPoints(w);
  let geometry = collectGeometry(w, false);
  const invisibleFloors = geometry.floors.length < MIN_VISIBLE_FLOORS;
  if (invisibleFloors) {
    console.error(`${id}: ${geometry.floors.length} visible floors, the map also draws the invisible solid floors`);
    geometry = collectGeometry(w, true);
  }
  const { floors, walls } = geometry;
  const support = floorSupport(floors, points);
  const edges = heightBands(floors, FLOOR_RAMP.length);
  const nBands = Math.max(1, edges.length - 1);
  const byBand = Array.from({ length: nBands }, () => new Map());
  for (const f of floors) {
    const b = bandOf(edges, f.y);
    if (!byBand[b].has(f.key)) byBand[b].set(f.key, []);
    byBand[b].get(f.key).push(f.verts);
  }
  const modelPoints = (key) => w.models[Number(key)].points;
  const bandPaths = byBand.map((models) => {
    const loops = [];
    for (const [key, polys] of models) for (const l of unionLoops(polys, modelPoints(key))) { const q = simplifyLoop(l); if (q) loops.push(q); }
    return pathData(loops);
  });
  const markers = markersOf(w);
  const { minX, minY, maxX, maxY } = frameBox(w, floors, markers);
  const span = Math.max(maxX - minX, maxY - minY);
  const pad = Math.round(span * 0.03);
  const scaleLen = niceScale(maxX - minX);
  const vb = [Math.floor(minX - pad), Math.floor(minY - pad), Math.ceil(maxX - minX + 2 * pad), Math.ceil(maxY - minY + 2 * pad + span * 0.06)];
  const sw = Math.max(2, Math.round(span / 900));
  const segs = wallSegments(walls, opts.minWall);
  const wallD = segs.map(([x1, y1, x2, y2]) => `M${x1} ${y1}l${x2 - x1} ${y2 - y1}`).join("");
  const vols = aiVolumes(w);
  const r = Math.max(8, Math.round(span / 140));
  const sy = vb[1] + vb[3] - Math.round(span * 0.03), sx = vb[0] + pad;
  const fs = Math.round(span / 60);
  const svg = [
    `<svg xmlns="http://www.w3.org/2000/svg" viewBox="${vb.join(" ")}" width="1200" height="${Math.round((1200 * vb[3]) / vb[2])}">`,
    `<title>${esc(id)}</title>`,
    `<g stroke="none" fill-rule="nonzero">`,
    ...bandPaths.map((d, i) => (d ? `<path fill="${FLOOR_RAMP[Math.min(i, FLOOR_RAMP.length - 1)]}" d="${d}"/>` : "")),
    `</g>`,
    opts.aiVolumes ? `<g fill="none" stroke="${AI_VOLUME_COLOR}" stroke-width="${sw / 2}" stroke-opacity="0.8">${vols.map((v) => `<rect x="${v[0]}" y="${v[1]}" width="${v[2]}" height="${v[3]}"/>`).join("")}</g>` : "",
    `<path fill="none" stroke="${WALL_COLOR}" stroke-width="${sw}" stroke-linecap="round" d="${wallD}"/>`,
    `<g font-family="sans-serif" font-weight="bold" font-size="${Math.round(r * 1.5)}" fill="#1f2937" stroke="#ffffff" stroke-width="${r / 3}" paint-order="stroke">${markers.map((m) => markerShape(m, r)).join("")}</g>`,
    `<g fill="${WALL_COLOR}" stroke="${WALL_COLOR}" font-family="sans-serif" font-size="${fs}"><path stroke-width="${sw * 2}" fill="none" d="M${sx} ${sy - fs / 2}v${fs / 2}h${scaleLen}v${-fs / 2}"/><text stroke="none" x="${sx + scaleLen + fs / 2}" y="${sy}">${scaleLen} unités</text></g>`,
    `</svg>`,
  ].join("\n");
  return { svg, invisibleFloors, support, edges, segs: segs.length, floors: floors.length, vols: vols.length, markers, bounds: { minX: Math.round(minX), maxX: Math.round(maxX), minZ: Math.round(-maxY), maxZ: Math.round(-minY), minY: edges[0], maxY: edges.at(-1) }, scaleLen };
}

function mapWorld(id) {
  const found = findRetailWorld(gameDir, id);
  if (!found) throw new Error(`${id}: not found in ${gameDir}`);
  const w = readWorld(found.data);
  const bad = w.sections.filter((s) => !s.ok);
  if (bad.length) throw new Error(`${id}: sections out of place: ${bad.map((s) => s.name).join(", ")}`);
  const tries = [{ minWall: MIN_WALL_LENGTH, aiVolumes: true }, { minWall: MIN_WALL_LENGTH * 2, aiVolumes: true }, { minWall: MIN_WALL_LENGTH * 4, aiVolumes: true }, { minWall: MIN_WALL_LENGTH * 4, aiVolumes: false }];
  let res, used;
  for (const t of tries) {
    res = render(id, w, t);
    used = t;
    if (Buffer.byteLength(res.svg) <= MAX_BYTES) break;
    console.error(`${id}: ${Buffer.byteLength(res.svg)} bytes with walls of ${t.minWall} or more${t.aiVolumes ? "" : " and no AI volume"}, over ${MAX_BYTES}`);
  }
  if (used !== tries[0]) console.error(`${id}: map drawn with walls of ${used.minWall} or more${used.aiVolumes ? "" : " and no AI volume"} to fit the size limit`);
  const file = `${id}.svg`;
  writeFileSync(join(outDir, file), res.svg);
  const counts = {};
  for (const m of res.markers) counts[m.kind] = (counts[m.kind] ?? 0) + 1;
  return {
    id, map: file, source: found.file.split("/").pop(), size: Buffer.byteLength(res.svg), bounds: res.bounds, heights: res.edges,
    scaleBar: res.scaleLen, invisibleFloors: res.invisibleFloors, floorSupport: { ...res.support, share: Math.round(res.support.share * 100) / 100 }, wallMinLength: used.minWall, aiVolumes: used.aiVolumes ? res.vols : 0, floorPolygons: res.floors, wallSegments: res.segs, counts,
    markers: res.markers.map(({ kind, tag, label, x, y, h }) => ({ tag, kind, label, x, z: -y, y: h })),
  };
}

if (args.includes("--legend")) { console.log(JSON.stringify(LEGEND)); process.exit(0); }
if (!outDir) { console.error("usage: node ltworld-map.mjs --out <dir> [--game <dir>] <world>... | --all"); process.exit(2); }
mkdirSync(outDir, { recursive: true });
const ids = all ? retailWorldIds().filter((id) => !id.endsWith("cin")) : args;
let failed = 0;
for (const id of ids) {
  try { console.log(JSON.stringify(mapWorld(id))); }
  catch (e) { failed++; console.log(JSON.stringify({ id, map: null, error: e.message })); }
}
process.exit(failed ? 1 : 0);
