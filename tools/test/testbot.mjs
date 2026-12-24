#!/usr/bin/env node
// Drive the Tron test bot (LT_TESTBOT) with a script of commands and wait for the result of each one.
//
// usage: testbot.mjs [options] <script.txt>
//   A script with a header of "@" lines is a sandbox scenario (docs/sandbox.md): the driver builds or derives
//   its world, mounts the folder and starts the world, then runs "wait-for playing" before the script.
//   --rundir <dir>     the run dir of the game (default: LT_RUNDIR, else build-macos/rundir of this repository)
//   --out <dir>        the directory of the logs (default: /tmp/testbot-<script name>)
//   --world <name>     start this world of retailsingleplayer, for example m01-01, or a world path with a "/"
//                      (for example worlds/sandbox/box)
//   --rez <dir>        one more resource tree after the retail ones: a .rez file or a folder (a sandbox world)
//   --attach <file>    do not start a game: send the commands to the command file of a running bot
//   --timescale <n>    +TimeScale (default 1)
//   --keep             keep the game running at the end
//   --record           record the run for tools/replay (LT_RECORD=<out>/run.rec); the driver adds its own lines
//   --cmd-timeout <s>  the real-time limit of one command (default 900): a frozen game does not hang the driver
//   --retry-cap <n>    the most retries from checkpoints in one world (default 12); after it, the run fails
//   --exe <cmd>        the command that starts the game (default ./Lithtech)
//   --docker <arch>    run the Linux build (arm64 or amd64) in its Docker image (docs/linux.md).
//                      The logs must be in the repository (default: <build dir>/bot-<script name>).
//
// The game runs silent (ALSOFT_DRIVERS=null) and behind the other windows (LT_NO_RAISE=1).
// ALSOFT_DRIVERS=wave in the environment records the sound to the file of ALSOFT_CONF ([wave] file=...) instead.
// A script line is a bot command (see docs/test-bot.md), or one of these driver lines:
//   wait-for log <regex> [timeout <s>]   wait for a new line of the game log
//   expect <regex>                       the text of the last result must match
//   shot <name>                          copy the last frame dump to <out>/<name>.png (needs LT_GL_DUMP and ImageMagick)
//   grab <regex>                         keep the groups of the regex on the last result as $1 to $9 for the next lines.
//                                        After a failed command, grab fails, and a line with an empty $n is skipped.
//   grab-all <regex>                     as grab, but it also fails if a line failed since the last grab or grab-all:
//                                        the check at the end of a stage of optional lines
//   grab-any <regex>                     as grab, also after a failed command: for example the names in a failed "zone" result
//   $<n> <line>                          runs the line only if $<n> has a value
//   !$<n> <line>                         runs the line only if $<n> has no value, for example a retry after a failure
//   ?<command>                           a failure of this command does not stop the script
//   ~<command>                           (after ?, !$<n> or $<n>) an expected failure: it does not count for grab-all
//   end                                  ends the script here, for example "$1 end" after the level changed
//   retryskip <label>...                 after the k-th load of the last checkpoint, goes on after "label <k-th name>"
//                                        (the list repeats); on the first pass it does nothing: each retry does other work
//   retrycap <n>                         from here, the most retries from checkpoints in one world (see --retry-cap)
// Each bot command gets the id s<line number>. The script stops at the first failure.
import { spawn, spawnSync } from "node:child_process";
import { appendFileSync, closeSync, existsSync, mkdirSync, openSync, readFileSync, readSync, renameSync, rmSync, statSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { isScenario, prepareScenario } from "../world/scenario.mjs";
import { CheckpointStack, DEFAULT_RETRY_CAP, worldName } from "./checkpoints.mjs";

const REPO = resolve(dirname(fileURLToPath(import.meta.url)), "..", "..");
const opts = { timescale: "1", exe: "./Lithtech" };
const rest = [];
const argv = process.argv.slice(2);
for (let i = 0; i < argv.length; i++) {
  const a = argv[i];
  if (a === "--keep") opts.keep = true;
  else if (a === "--record") opts.record = true;
  else if (a.startsWith("--")) opts[a.slice(2)] = argv[++i];
  else rest.push(a);
}
const scriptPath = rest[0];
if (!scriptPath) {
  console.error("usage: testbot.mjs [--rundir dir] [--out dir] [--world name | --attach file | --docker arm64|amd64] [--timescale n] [--keep] <script.txt>");
  process.exit(2);
}
const RUN = resolve(opts.rundir ?? process.env.LT_RUNDIR ?? join(REPO, "build-macos", "rundir"));
const NAME = basename(scriptPath).replace(/\.[^.]*$/, "");
const DOCKER_BUILD = { arm64: "build-tron-arm64", amd64: "build-tron" }[opts.docker];
if (opts.docker && !DOCKER_BUILD) {
  console.error("--docker needs arm64 or amd64");
  process.exit(2);
}
const OUT = resolve(opts.out ?? (DOCKER_BUILD ? join(REPO, DOCKER_BUILD, `bot-${NAME}`) : `/tmp/testbot-${NAME}`));
// The container sees the repository at its host path, so the paths of the files are the same on both sides.
if (DOCKER_BUILD && !OUT.startsWith(REPO + "/")) {
  console.error(`--docker: the logs must be in the repository, not ${OUT}`);
  process.exit(2);
}
mkdirSync(OUT, { recursive: true });
// A scenario file (a header of "@" lines, docs/sandbox.md) gives the world, the resource folder and the speed.
let scriptLines = readFileSync(scriptPath, "utf8").split("\n");
let scenario = null;
const scenarioLog = [];
if (isScenario(scriptLines)) {
  try {
    scenario = prepareScenario(scriptPath, { rez: opts.rez, defaultRez: join(OUT, "rez"), log: (l) => scenarioLog.push(l) });
  } catch (e) {
    console.error(`scenario: ${e.message}`);
    process.exit(2);
  }
  scriptLines = scenario.lines;
  opts.world = opts.world ?? scenario.world;
  if (scenario.rez) opts.rez = scenario.rez;
  if (scenario.timescale && !argv.includes("--timescale")) opts.timescale = scenario.timescale;
}
const cmdFile = opts.attach ? resolve(opts.attach) : join(OUT, "bot.cmd");
const botLog = cmdFile + ".log";
const gameLog = join(OUT, "game.log");
const transcript = join(OUT, "run.txt");
writeFileSync(transcript, "");
const recordFile = opts.record && !opts.attach ? join(OUT, "run.rec") : null;
if (recordFile) rmSync(recordFile, { force: true });
const say = (line) => {
  console.log(line);
  appendFileSync(transcript, line + "\n");
  // One write on an O_APPEND file: the lines of the game do not mix with it.
  if (recordFile) appendFileSync(recordFile, JSON.stringify({ k: "drv", w: Date.now(), x: line }) + "\n");
};
scenarioLog.forEach(say);

// The game watches its owners and quits when one of them is gone (LT_OWNER_PID): this driver, and the
// nearest "claude" ancestor, so that a game that an agent started in the background ends with the agent.
// With --keep the game outlives the driver: then only the agent, else the shell of the driver.
// An LT_OWNER_PID in the environment replaces the agent.
function findAgent() {
  for (let pid = process.ppid, n = 0; pid > 1 && n < 64; n++) {
    const r = spawnSync("ps", ["-o", "ppid=,comm=", "-p", String(pid)], { encoding: "utf8" });
    const m = (r.stdout ?? "").trim().match(/^(\d+)\s+(.*)$/);
    if (!m) break;
    if (basename(m[2]) === "claude") return pid;
    pid = Number(m[1]);
  }
  // A driver that an agent started with nohup loses its ancestors when the shell of the agent ends.
  const pid = Number(process.env.CLAUDE_PID);
  if (pid > 1) {
    const r = spawnSync("ps", ["-o", "comm=", "-p", String(pid)], { encoding: "utf8" });
    if (basename((r.stdout ?? "").trim()) === "claude") return pid;
  }
  return 0;
}
function ownerPids() {
  const given = (process.env.LT_OWNER_PID ?? "").split(",").map(Number).filter((pid) => pid > 1);
  const agents = given.length ? given : [findAgent() || (opts.keep ? process.ppid : 0)];
  const owners = opts.keep ? agents : [process.pid, ...agents];
  return [...new Set(owners.filter((pid) => pid > 1))].join(",");
}

let game = null;
let exited = false;
let container = null;
if (!opts.attach) {
  for (const f of [cmdFile, botLog, cmdFile + ".reading"]) rmSync(f, { force: true });
  const env = {
    ...process.env,
    ALSOFT_DRIVERS: process.env.ALSOFT_DRIVERS === "wave" ? "wave" : "null", LT_NO_RAISE: "1", LT_CONSOLE_STDERR: "1", LT_TESTBOT: cmdFile,
  };
  if (recordFile) env.LT_RECORD = recordFile;
  if (!DOCKER_BUILD) env.LT_OWNER_PID = ownerPids();
  else if (!opts.keep) env.LT_STDIN_OWNER = "1";
  const args = ["-rez", "GameDLL.rez", "-rez", "Gamep3.rez", "-rez", "Gamep4.rez", "-rez", "gamep5.rez", "-rez", "gamep6.rez",
    "+TimeScale", opts.timescale, "+DisableMovies", "1"];
  if (opts.rez) args.splice(10, 0, "-rez", resolve(opts.rez));
  if (opts.world) args.push("+runworld", opts.world.includes("/") ? opts.world : "worlds/retailsingleplayer/" + opts.world);
  // A game of an agent must never take the screen of the owner. The last argument wins over display.cfg and the profile.
  args.push("+windowed", "1");
  const logFd = openSync(gameLog, "w");
  let [exe, ...exeArgs] = opts.exe.split(" ");
  if (DOCKER_BUILD) {
    const image = opts.docker === "amd64" ? "lithtech-tron-build" : "lithtech-tron-build:arm64";
    const gameDir = process.env.TRON_GAME_DIR ?? join(process.env.HOME, "games", "tron2");
    // The PIDs of the host do not exist in the container. There, tron-bot.sh stops the game when the standard input
    // of the container closes: docker run -i closes it when this driver ends, even after a SIGKILL.
    const names = new Set(["LT_TESTBOT", "LT_NO_RAISE", "LT_CONSOLE_STDERR", ...Object.keys(env).filter((k) => k.startsWith("LT_") && k !== "LT_OWNER_PID")]);
    container = `testbot-${process.pid}-${NAME}`.replace(/[^a-zA-Z0-9_.-]/g, "_");
    exe = "docker";
    exeArgs = ["run", "--rm", "-i", "--init", "--name", container, "--label", `lt.testbot.owner=${ownerPids()}`,
      "--platform", `linux/${opts.docker}`, ...[...names].flatMap((k) => ["-e", k]),
      "-v", `${REPO}:${REPO}`, "-v", `${REPO}:/src`, "-v", `${gameDir}:/game:ro`, image,
      "/src/platform/linux/tron-bot.sh", `/src/${DOCKER_BUILD}/rundir`];
  }
  game = spawn(exe, [...exeArgs, ...args], { cwd: DOCKER_BUILD ? REPO : RUN, env, stdio: [env.LT_STDIN_OWNER ? "pipe" : "ignore", logFd, logFd] });
  closeSync(logFd);
  say(`game pid ${game.pid}, run dir ${DOCKER_BUILD ? `${DOCKER_BUILD}/rundir (Docker ${container})` : RUN}, logs ${OUT}, owners ${DOCKER_BUILD ? (env.LT_STDIN_OWNER ? "the input of the container" : "none (--keep)") : env.LT_OWNER_PID}`);
  game.on("exit", (code, signal) => {
    exited = true;
    say(`game exit ${code ?? signal}`);
  });
}
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
const killContainer = () => {
  if (container) spawnSync("docker", ["rm", "-f", container], { stdio: "ignore" });
};
// Stops the game and waits for its end: SIGTERM, then SIGKILL after 3 s.
async function stop() {
  if (!game || exited) return;
  game.kill("SIGTERM");
  for (let i = 0; i < 30 && !exited; i++) await sleep(0.1);
  if (exited) return;
  say("the game did not stop in 3 s after SIGTERM: SIGKILL");
  game.kill("SIGKILL");
  killContainer();
  for (let i = 0; i < 20 && !exited; i++) await sleep(0.1);
}
let stopping = false;
for (const signal of ["SIGINT", "SIGTERM", "SIGHUP"]) {
  process.on(signal, async () => {
    if (stopping) return;
    stopping = true;
    say(`${signal}: stop the game`);
    await stop();
    process.exit(1);
  });
}
// The last chance, for example after an uncaught error: a game that the driver started does not outlive it.
process.on("exit", () => {
  if (!game || exited || opts.keep) return;
  try {
    game.kill("SIGKILL");
  } catch {}
  killContainer();
});

const bitCount = (n) => { let c = 0; for (; n; n &= n - 1) c++; return c; };
// Reads the new lines of a growing file.
function tail(path, fromEnd = false) {
  let pos = fromEnd && existsSync(path) ? statSync(path).size : 0;
  let partial = "";
  return () => {
    if (!existsSync(path)) return [];
    const size = statSync(path).size;
    if (size < pos) pos = 0;
    if (size === pos) return [];
    const fd = openSync(path, "r");
    const buf = Buffer.alloc(size - pos);
    readSync(fd, buf, 0, buf.length, pos);
    closeSync(fd);
    pos = size;
    const lines = (partial + buf.toString("latin1")).split("\n");
    partial = lines.pop();
    return lines;
  };
}
// An attached run starts after the results of the earlier runs, which used the same ids.
const readBot = tail(botLog, Boolean(opts.attach));
const readGame = tail(gameLog);
const gameLines = [];
const pollGame = () => {
  for (const l of readGame()) gameLines.push(l);
};
// The world of the game, from the lines "Loaded world: <path>" of the game log (a load of a save also writes one).
// An attached run has no game log of its own: an old game.log in the out dir would give a wrong world.
const readWorlds = opts.attach ? () => [] : tail(gameLog);
let world = "";
let worldUnknownSaid = false;
function currentWorld() {
  for (const l of readWorlds()) {
    const m = l.match(/Loaded world: (\S+)/);
    if (m) world = worldName(m[1]);
  }
  if (!world && !worldUnknownSaid) {
    worldUnknownSaid = true;
    say("no \"Loaded world\" line in the game log: the checkpoints count in the world \"unknown\"");
  }
  return world || "unknown";
}

// With LT_GL_DUMP, a copy of the frame dump 0.5 s after the post-load screen starts to wait for a key: <out>/postload-<n>.png.
let postloadShots = 0;
let postloadDue = 0;
function watchPostload(l) {
  if (/post-load screen waits for a key/.test(l)) postloadDue = Date.now() + 500;
  if (!postloadDue || Date.now() < postloadDue) return;
  postloadDue = 0;
  const frame = process.env.LT_GL_DUMP;
  if (!frame) return;
  const name = `postload-${++postloadShots}`;
  if (!existsSync(frame)) {
    say(`shot ${name} skipped: no frame dump at ${frame}`);
    return;
  }
  spawnSync("magick", [frame, join(OUT, `${name}.png`)]);
  say(`shot ${name}`);
}

let lastResult = "";
let vars = [];
let lastFailed = false;
let failedSinceGrab = false;
let failed = false;
// The time of the first reply that saw a dead player, until a load: a script that does not load within 20 s fails.
let deadSince = 0;
let deadVerb = "";
// Sends one bot command and waits for its result. Null if the game stopped or did not answer.
async function runBot(id, line) {
  return (await runBots([[id, line]]))[0];
}
// Sends the commands in one write of the command file, then waits for the result of each one, in order.
// The bot starts one queued command per frame: a batch costs about one frame per command, not one poll of the driver.
// The result of each command is null if the game stopped or did not answer.
async function runBots(cmds) {
  const t = ((Date.now() - start) / 1000).toFixed(1);
  // The bot renames the command file, reads it and removes it. A line appended between the rename and the read
  // goes into the removed file. So the command file appears only whole, by a rename, after the bot took the last one.
  const waitUntil = Date.now() + 5000;
  while (existsSync(cmdFile) && Date.now() < waitUntil) await sleep(0.05);
  const pending = existsSync(cmdFile) ? readFileSync(cmdFile, "utf8") : "";
  writeFileSync(cmdFile + ".new", pending + cmds.map(([id, line]) => `@${id} ${line}\n`).join(""));
  renameSync(cmdFile + ".new", cmdFile);
  const found = new Map();
  const cap = Date.now() + Number(opts["cmd-timeout"] ?? 900) * 1000;
  while (found.size < cmds.length && !exited && Date.now() < cap) {
    for (const l of readBot()) {
      watchPostload(l);
      const r = l.match(/LTBOT (\S+) (ok|fail) ?(.*)$/);
      if (r && cmds.some(([id]) => id === r[1]) && !found.has(r[1])) found.set(r[1], [r[0], r[2], r[3]]);
    }
    watchPostload("");
    if (found.size < cmds.length) await sleep(0.1);
  }
  const results = [];
  for (const [id, line] of cmds) {
    const result = found.get(id) ?? null;
    results.push(result);
    if (!result) {
      say(`[${t}] ${id} ${line} -> no result: ${exited ? "the game stopped" : "no answer in real time (--cmd-timeout)"}`);
      failed = true;
      continue;
    }
    lastResult = result[2];
    lastFailed = result[1] === "fail";
    const verb = line.replace(/^\?/, "").split(/\s+/)[0];
    if (lastFailed && /the player (is dead|died)|the mission failed/.test(lastResult) && !deadSince) {
      deadSince = Date.now();
      deadVerb = verb;
    }
    // A multiplayer player respawns: the command that failed on the death now succeeds.
    if (/^load /.test(line) || (!lastFailed && verb === deadVerb)) deadSince = 0;
    say(`[${((Date.now() - start) / 1000).toFixed(1)}] ${id} ${line} -> ${result[1]} ${result[2]}`);
  }
  return results;
}

const lines = scriptLines;
const start = Date.now();
// A scenario starts when the player plays in its world.
if (scenario) {
  const r = await runBot("s0", "wait-for playing timeout 120");
  if (!r || r[1] !== "ok") failed = true;
}
// The bot settings live in the bot process, not in a save: a checkpoint keeps the settings of its line, and a retry sets them again.
const settingKinds = ["timescale", "speed", "climb", "guard", "notes", "react", "immune", "alarms", "cinematics", "outrun", "aura", "reserve", "noitem", "noweapon", "hogbudget", "loot", "hogpeek"];
let settings = new Map();
function keepSetting(line) {
  const w = line.split(" ");
  if (!settingKinds.includes(w[0])) return;
  const many = ["aura", "noitem", "noweapon"].includes(w[0]);
  if (many && w[1] === "clear") for (const k of [...settings.keys()]) if (k.startsWith(w[0] + " ")) settings.delete(k);
  const key = many ? line : w[0];
  settings.delete(key);
  settings.set(key, line);
}
// Checkpoints form a stack: when the loads of the last one are used up, or its load gives no live player, the one before it takes over.
const retryCap = Number(opts["retry-cap"] ?? DEFAULT_RETRY_CAP);
if (!(retryCap >= 0)) {
  console.error("--retry-cap needs a number");
  process.exit(2);
}
const checkpoints = new CheckpointStack({ retryCap });
let capped = "";
for (let n = 0; n < lines.length; n++) {
  if (!failed && deadSince && Date.now() - deadSince > 20000) {
    say(`[${((Date.now() - start) / 1000).toFixed(1)}] the player is dead or the mission failed, for 20 s with no load`);
    failed = true;
  }
  if (failed) {
    deadSince = 0;
    if (exited) break;
    const next = checkpoints.next();
    const tt = ((Date.now() - start) / 1000).toFixed(1);
    for (const l of next.lines) say(`[${tt}] ${l}`);
    capped = next.capped;
    const cp = next.cp;
    if (!cp) break;
    const retries = checkpoints.retries;
    failed = false;
    say(`[${tt}] retry ${retries}: load checkpoint ${cp.slot} of line ${cp.line + 1}, ${checkpoints.describe(cp)}`);
    const r = await runBot(`r${retries}l`, `load ${cp.slot}`);
    if (!r) break;
    // The settings of the failed play must not run in the wait for play: a guard or react fight there killed
    // the player after a load (chain5: m05-01 at the Seeker, m09-01 at checkpoint 84).
    settings = new Map(cp.settings);
    // The player can stand in enemy fire after the load: all the settings go to the bot in one batch.
    if (r[1] === "ok" && settings.size) await runBots([...settings.values()].map((l, k) => [`r${retries}s${k}`, l]));
    // Right after a load the client can still report the death of the play before (t119a): ask again.
    let p = null;
    for (let k = 0; r[1] === "ok" && k < 4 && !exited && (!p || p[1] !== "ok"); ++k) {
      if (k) await sleep(1);
      p = await runBot(`r${retries}p${k}`, "wait-for playing timeout 200");
      if (!p) break;
    }
    if (!p || p[1] !== "ok") {
      say(`[${((Date.now() - start) / 1000).toFixed(1)}] checkpoint ${cp.slot} gives no live player: the checkpoint before it takes over`);
      for (const l of checkpoints.noPlayer(cp)) say(`[${((Date.now() - start) / 1000).toFixed(1)}] ${l}`);
      failed = true;
      n--;
      continue;
    }
    deadSince = 0;
    vars = [];
    lastFailed = false;
    failedSinceGrab = false;
    n = cp.line;
    continue;
  }
  let line = lines[n].trim();
  if (!line || line.startsWith("#")) continue;
  const optional = line.startsWith("?");
  if (optional) line = line.slice(1).trim();
  let missing = false;
  const guard = line.match(/^(!?)\$(\d) (.*)$/);
  if (guard) {
    const v = vars[Number(guard[2]) - 1];
    const empty = v === undefined || v === "";
    if (guard[1] ? !empty : empty) missing = true;
    line = guard[3];
  }
  const expectFail = line.startsWith("~");
  if (expectFail) line = line.slice(1).trim();
  line = line.replace(/\$(\d)/g, (_, d) => {
    const v = vars[Number(d) - 1];
    if (v === undefined || v === "") missing = true;
    return v ?? "";
  });
  if (missing) {
    say(`[${((Date.now() - start) / 1000).toFixed(1)}] skip: ${line} (no value)`);
    continue;
  }
  const t = ((Date.now() - start) / 1000).toFixed(1);
  if (exited) {
    say(`[${t}] the game is not running: stop at line ${n + 1}`);
    failed = true;
    break;
  }
  let m;
  if (line === "end") {
    say(`[${t}] end at line ${n + 1}`);
    break;
  }
  if (/^label \S+$/.test(line)) continue;
  if (line === "checkpoint off") {
    checkpoints.off();
    say(`[${t}] checkpoint off`);
    continue;
  }
  if ((m = line.match(/^checkpoint (\d+)(?: (\d+))?(?: minhealth (\d+))?$/))) {
    // A save with less health than minhealth would make a retry point that dies again: the checkpoint before it stays.
    if (m[3]) {
      const h = await runBot(`s${n + 1}h`, `wait-for health ${m[3]} timeout 0.1`);
      if (!h) break;
      if (h[1] !== "ok") {
        say(`[${t}] ${line} -> skip: ${h[2]}`);
        continue;
      }
    }
    const r = await runBot(`s${n + 1}`, `save ${m[1]}`);
    if (!r) break;
    if (r[1] !== "ok") {
      failed = true;
      continue;
    }
    // A dropped slot still saves: the in-script "load <slot>" lines read the file.
    for (const l of checkpoints.saved({ slot: m[1], world: currentWorld(), line: n, tries: Number(m[2] ?? 3), settings })) say(`[${t}] ${l}`);
    continue;
  }
  if ((m = line.match(/^retrycap (\d+)$/))) {
    checkpoints.retryCap = Number(m[1]);
    say(`[${t}] retrycap ${m[1]}`);
    continue;
  }
  if ((m = line.match(/^retryskip (.+)$/))) {
    const cp = checkpoints.top();
    if (!cp || !cp.loads) {
      say(`[${t}] ${line} -> first pass: no skip`);
      continue;
    }
    const names = m[1].trim().split(/\s+/);
    const name = names[(cp.loads - 1) % names.length];
    const to = lines.findIndex((l, i) => i > n && l.trim() === `label ${name}`);
    if (to < 0) {
      say(`[${t}] ${line} -> fail: no line "label ${name}" after line ${n + 1}`);
      failed = true;
      break;
    }
    say(`[${t}] ${line} -> load ${cp.loads} of checkpoint ${cp.slot}: skip to line ${to + 1}`);
    n = to;
    continue;
  }
  if ((m = line.match(/^skipto (\S+)$/))) {
    const to = lines.findIndex((l, i) => i > n && l.trim() === `label ${m[1]}`);
    if (to < 0) {
      say(`[${t}] ${line} -> fail: no line "label ${m[1]}" after line ${n + 1}`);
      failed = true;
      break;
    }
    say(`[${t}] ${line} -> skip to line ${to + 1}`);
    n = to;
    continue;
  }
  if ((m = line.match(/^wait-for log (.*?)(?: timeout (\d+(?:\.\d+)?))?$/))) {
    const re = new RegExp(m[1]);
    const limit = Number(m[2] ?? 120);
    pollGame();
    gameLines.length = 0;
    const until = Date.now() + limit * 1000;
    let hit = null;
    while (!hit && Date.now() < until && !exited) {
      pollGame();
      hit = gameLines.find((l) => re.test(l));
      if (!hit) await sleep(0.1);
    }
    lastResult = hit ?? "";
    lastFailed = !hit;
    if (!hit) failedSinceGrab = true;
    say(`[${t}] ${line} -> ${hit ? "ok " + hit.trim() : "fail timeout"}`);
    if (!hit && !optional) failed = true;
    continue;
  }
  if ((m = line.match(/^expect (.*)$/))) {
    const ok = new RegExp(m[1]).test(lastResult);
    if (!ok) failedSinceGrab = true;
    say(`[${t}] ${line} -> ${ok ? "ok" : "fail: " + lastResult}`);
    if (!ok && !optional) failed = true;
    continue;
  }
  if ((m = line.match(/^grab(-all|-any)? (.*)$/))) {
    const g = (lastFailed && m[1] !== "-any") || (m[1] === "-all" && failedSinceGrab) ? null : lastResult.match(new RegExp(m[2], "i"));
    failedSinceGrab = false;
    vars = g ? g.slice(1) : [];
    say(`[${t}] ${line} -> ${g ? "ok " + vars.join(" ") : "fail: " + (lastFailed || m[1] !== "-all" ? lastResult : "a line failed since the last grab")}`);
    if (!g && !optional) failed = true;
    continue;
  }
  if ((m = line.match(/^shot (\S+)$/))) {
    const frame = process.env.LT_GL_DUMP;
    if (frame && existsSync(frame)) spawnSync("magick", [frame, join(OUT, `${m[1]}.png`)]);
    say(`[${t}] shot ${m[1]}${frame ? "" : " (no LT_GL_DUMP)"}`);
    continue;
  }
  const id = `s${n + 1}`;
  if ((m = line.match(/^use-dumps(?: (\d+))?( items)?$/))) {
    // Use the core dumps near the player, the nearest first: they give back health and energy.
    // With "items", only the core dumps that hold items (the permission set that a dead AI drops), farther away.
    const st = await runBot(`${id}a`, `state ${m[1] ?? 600}`);
    if (!st) break;
    let dumps = [];
    try {
      const state = JSON.parse(readFileSync(cmdFile + ".state.json", "utf8"));
      // A permission set that the player has already is not an item to walk for.
      const owned = state.server.player?.psets ?? 0;
      const newItems = (o) => o.items - bitCount((o.psetItems ?? 0) & owned);
      for (const o of state.server.nearby) {
        if (m[2] && o.class === "CoreDump" && o.items > 0 && newItems(o) <= 0)
          say(`[${t}] ${line}: permission: skip ${o.name}: its items are permission sets that the player has (0x${(o.psetItems & owned).toString(16)})`);
      }
      dumps = state.server.nearby.filter((o) => o.class === "CoreDump" && (!m[2] || newItems(o) > 0)).sort((a, b) => a.dist - b.dist);
    } catch (e) {
      say(`[${t}] ${line} -> no state: ${e.message}`);
    }
    say(`[${t}] ${line} -> ${dumps.length} core dumps${dumps.map((o) => " " + o.name).join("")}`);
    for (const [i, o] of dumps.entries()) {
      if (!(await runBot(`${id}u${i}`, `use ${o.name} timeout ${m[2] ? 120 : 20}`))) break;
    }
    lastFailed = false;
    continue;
  }
  if ((m = line.match(/^refill(?: (\d+))?((?: (?:energy|health)(?: \d+)?)*)( run)?$/))) {
    // Uses the patch routines and the core dumps near the player, the nearest first, while the energy or the health
    // is under its target (without a number: the maximum). Without a target, it refills the energy.
    // With "run", the walks to the items run, and then the speed of the script comes back.
    const want = {};
    for (const w of (m[2] || " energy").trim().matchAll(/(energy|health)(?: (\d+))?/g)) want[w[1]] = w[2] ? Number(w[2]) : Infinity;
    const used = new Set();
    let stopped = false;
    let ran = false;
    for (let k = 0; k < 6 && !stopped; ++k) {
      const t = ((Date.now() - start) / 1000).toFixed(1);
      const st = await runBot(`${id}a${k}`, `state ${m[1] ?? 1200}`);
      if (!st) { stopped = true; break; }
      let state;
      try {
        state = JSON.parse(readFileSync(cmdFile + ".state.json", "utf8"));
      } catch (e) {
        say(`[${t}] ${line} -> no state: ${e.message}`);
        break;
      }
      const p = state.server.player;
      const need = [];
      if (want.energy !== undefined && p.energy < Math.min(want.energy, p.maxEnergy)) need.push(1);
      if (want.health !== undefined && p.health < Math.min(want.health, p.maxHealth)) need.push(0);
      if (!need.length) {
        say(`[${t}] ${line} -> health ${p.health} of ${p.maxHealth}, energy ${p.energy} of ${p.maxEnergy}: enough`);
        break;
      }
      const gives = (o, i) => o.gives && (o.gives[i] < 0 || o.gives[i] >= 5);
      const items = state.server.nearby
        .filter((o) => (o.class === "PatchRoutine" || o.class === "CoreDump") && !used.has(o.name) && need.some((i) => gives(o, i)))
        .sort((a, b) => a.dist - b.dist);
      if (!items.length) {
        say(`[${t}] ${line} -> health ${p.health} of ${p.maxHealth}, energy ${p.energy} of ${p.maxEnergy}: no item left`);
        break;
      }
      const o = items[0];
      used.add(o.name);
      say(`[${t}] ${line} -> health ${p.health}, energy ${p.energy}: use ${o.class} ${o.name} (gives health ${o.gives[0]}, energy ${o.gives[1]}) at ${o.dist}`);
      if (m[3] && !ran) {
        ran = true;
        if (!(await runBot(`${id}r`, "speed run"))) { stopped = true; break; }
      }
      if (!(await runBot(`${id}u${k}`, `use ${o.name} timeout 30 reachable`))) stopped = true;
    }
    if (ran && !exited && !(await runBot(`${id}w`, settings.get("speed") ?? "speed walk"))) stopped = true;
    if (stopped && exited) break;
    lastFailed = false;
    continue;
  }
  const result = await runBot(id, line);
  if (!result) break;
  if (result[1] === "ok") keepSetting(line);
  if (result[1] === "fail" && !expectFail) failedSinceGrab = true;
  if (result[1] === "fail" && !optional && !expectFail) failed = true;
}
if (!opts.keep) await stop();
// A crash of the game (the crash handler of the test runs) and the end of an owner, from the game log.
const gameText = existsSync(gameLog) ? readFileSync(gameLog, "latin1").split("\n") : [];
const crash = gameText.findIndex((l) => /^CRASH /.test(l));
if (crash >= 0) {
  failed = true;
  for (const l of gameText.slice(crash, crash + 16)) say(`game: ${l}`);
}
for (const l of gameText.filter((l) => /^LTOWNER .*gone/.test(l))) say(`game: ${l}`);
const retries = checkpoints.retries;
const notes = [retries ? `${retries} retries from checkpoints` : "", capped ? `retry cap of ${capped}` : ""].filter(Boolean).join(", ");
say((failed ? "RESULT fail" : "RESULT ok") + (notes ? ` (${notes})` : ""));
process.exit(failed ? 1 : 0);
