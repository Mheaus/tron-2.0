// node --test tools/test/checkpoints.test.mjs
import { test } from "node:test";
import assert from "node:assert/strict";
import { CheckpointStack, worldName } from "./checkpoints.mjs";

// The end of m09-01 in the F4 chain script (line numbers of the file): the hard "zone all" at line 8363 fails
// after every checkpoint, because an IC that the saves 84, 87 and 85 hold alive stands out of reach.
const F4_M0901 = [
  { slot: "83", line: 8012, tries: 3 },
  { slot: "84", line: 8224, tries: 3 },
  { slot: "87", line: 8327, tries: 3 },
  { slot: "85", line: 8337, tries: 3 },
];
const F4_FAIL_LINE = 8363;

// Plays the script from the line `from` (exclusive) to the failure: each checkpoint line on the way saves.
function playTo(stack, checkpoints, from, failLine, world) {
  for (const c of checkpoints) if (c.line > from && c.line < failLine) stack.saved({ ...c, world });
}

// Plays the whole run: the first pass, then a load after each failure until no checkpoint is left or the cap stops it.
function run(stack, checkpoints, failLine, world, limit = 500) {
  const loads = [];
  const log = [];
  playTo(stack, checkpoints, -1, failLine, world);
  for (let k = 0; k < limit; k++) {
    const { cp, lines, capped } = stack.next();
    log.push(...lines);
    if (!cp) return { loads, log, capped };
    loads.push(cp.slot);
    playTo(stack, checkpoints, cp.line, failLine, world);
  }
  return { loads, log, capped: "limit" };
}

// The stack of the driver before the cap: a checkpoint line that plays again gets fresh tries.
class OldStack {
  constructor() {
    this.stack = [];
  }
  saved({ slot, line, tries }) {
    this.stack = this.stack.filter((c) => c.slot !== slot);
    this.stack.push({ slot, line, tries });
  }
  next() {
    while (this.stack.length && this.stack[this.stack.length - 1].tries <= 0) this.stack.pop();
    const cp = this.stack[this.stack.length - 1];
    if (cp) cp.tries--;
    return { cp: cp ?? null, lines: [], capped: "" };
  }
}

test("the old stack loops in the F4 85/87 case", () => {
  const { loads } = run(new OldStack(), F4_M0901, F4_FAIL_LINE, "m09-01");
  // F4: 85 85 85 87 85 85 85 87 ... as retries 12..31 of the F4 run.
  assert.deepEqual(loads.slice(0, 8), ["85", "85", "85", "87", "85", "85", "85", "87"]);
  assert.equal(loads.length, 255);
});

test("the cap of each slot stops the F4 85/87 loop", () => {
  const stack = new CheckpointStack({ retryCap: 100 });
  const { loads, log, capped } = run(stack, F4_M0901, F4_FAIL_LINE, "m09-01");
  assert.deepEqual(loads, ["85", "85", "85", "87", "87", "87", "84", "84", "84", "83", "83", "83"]);
  assert.equal(capped, "");
  assert.deepEqual(log, [
    "checkpoint 85 (m09-01) dropped: 3 of 3 loads used, cap used up",
    "checkpoint 87 (m09-01) dropped: 3 of 3 loads used, cap used up",
    "checkpoint 84 (m09-01) dropped: 3 of 3 loads used, cap used up",
    "checkpoint 83 (m09-01) dropped: 3 of 3 loads used, cap used up",
  ]);
});

test("a replayed line of a dropped slot does not bring it back", () => {
  const stack = new CheckpointStack();
  for (const c of F4_M0901) stack.saved({ ...c, world: "m09-01" });
  for (let k = 0; k < 3; k++) assert.equal(stack.next().cp.slot, "85");
  assert.equal(stack.next().cp.slot, "87");
  assert.deepEqual(stack.saved({ ...F4_M0901[3], world: "m09-01" }), [
    "checkpoint 85 (m09-01) of line 8338 stays dropped: 3 of 3 loads used, cap used up",
  ]);
  assert.equal(stack.top().slot, "87");
});

test("a replayed line keeps the loads of the run", () => {
  const stack = new CheckpointStack();
  stack.saved({ slot: "84", line: 10, tries: 3, world: "w" });
  stack.saved({ slot: "85", line: 20, tries: 3, world: "w" });
  stack.next();
  assert.deepEqual(stack.saved({ slot: "85", line: 20, tries: 3, world: "w" }), ["checkpoint 85 (w) of line 21 again: 1 of 3 loads used, 2 left"]);
  const { cp } = stack.next();
  assert.match(stack.describe(cp), /^1 tries left there \(w: load 2 of 3 in the run, world retry 2 of 12\)$/);
  // retryskip counts the loads since the line saved: this is the first load after the replay.
  assert.equal(cp.loads, 1);
});

test("the cap of retries of a world stops the run", () => {
  const stack = new CheckpointStack();
  const { loads, log, capped } = run(stack, [...F4_M0901, { slot: "86", line: 8340, tries: 5 }], F4_FAIL_LINE, "m09-01");
  assert.equal(loads.length, 12);
  assert.equal(capped, "m09-01");
  assert.equal(log[log.length - 1], "retry cap: 12 of 12 retries in m09-01 used: the run fails");
});

test("the retries of a world do not count against another world", () => {
  const stack = new CheckpointStack({ retryCap: 2 });
  stack.saved({ slot: "120", line: 1, tries: 5, world: "m05-01" });
  assert.ok(stack.next().cp);
  assert.ok(stack.next().cp);
  stack.saved({ slot: "90", line: 2, tries: 5, world: "m05-02" });
  assert.equal(stack.next().cp.slot, "90");
  assert.equal(stack.next().cp.slot, "90");
  assert.equal(stack.next().capped, "m05-02");
});

test("a failure in the next world that loads a checkpoint of the world before counts in that world", () => {
  const stack = new CheckpointStack({ retryCap: 1 });
  stack.saved({ slot: "121", line: 1, tries: 3, world: "m05-01" });
  assert.equal(stack.next().cp.world, "m05-01");
  // The load goes back to m05-01; the world changes to m05-02 again, and its line fails again.
  const { cp, capped } = stack.next();
  assert.equal(cp, null);
  assert.equal(capped, "m05-01");
});

test("a slot number in two worlds has two budgets", () => {
  const stack = new CheckpointStack();
  stack.saved({ slot: "87", line: 1021, tries: 3, world: "m02-02" });
  stack.next();
  stack.next();
  stack.saved({ slot: "87", line: 8327, tries: 3, world: "m09-01" });
  assert.equal(stack.stack.length, 1);
  const { cp } = stack.next();
  assert.equal(stack.describe(cp), "2 tries left there (m09-01: load 1 of 3 in the run, world retry 1 of 12)");
});

test("a load with no live player drops the slot for good", () => {
  const stack = new CheckpointStack();
  stack.saved({ slot: "1", line: 1, tries: 3, world: "w" });
  stack.saved({ slot: "2", line: 2, tries: 3, world: "w" });
  const { cp } = stack.next();
  assert.deepEqual(stack.noPlayer(cp), ["checkpoint 2 (w) dropped: 1 of 3 loads used, no live player"]);
  const next = stack.next();
  assert.equal(next.cp.slot, "1");
  assert.deepEqual(next.lines, []);
  assert.deepEqual(stack.saved({ slot: "2", line: 2, tries: 3, world: "w" }), [
    "checkpoint 2 (w) of line 3 stays dropped: 1 of 3 loads used, no live player",
  ]);
});

test("checkpoint off empties the stack but keeps the loads of the run", () => {
  const stack = new CheckpointStack();
  stack.saved({ slot: "5", line: 1, tries: 2, world: "w" });
  stack.next();
  stack.off();
  assert.equal(stack.next().cp, null);
  stack.saved({ slot: "5", line: 1, tries: 2, world: "w" });
  stack.next();
  assert.equal(stack.next().cp, null);
});

test("world names from the lines of the game log", () => {
  assert.equal(worldName("Worlds\\RetailSinglePlayer\\m01-02"), "m01-02");
  assert.equal(worldName("worlds/retailsingleplayer/m01-01"), "m01-01");
});
