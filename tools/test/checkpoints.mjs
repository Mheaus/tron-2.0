// The checkpoint stack of the test bot driver (testbot.mjs), with no game: the tests feed it a sequence of saves and failures.
//
// A slot of a world has a budget of loads for the whole run: the tries of its checkpoint line. A replay of the line
// does not give new tries. A slot with no loads left, or whose load gave no live player, is dropped for good.
// Each world has a cap of retries for the whole run; after it, the run fails.

/** The default cap of retries in one world. */
export const DEFAULT_RETRY_CAP = 12;

/** The name of a world from a world path: "Worlds\\RetailSinglePlayer\\m01-02" gives "m01-02". */
export function worldName(path) {
  return path.split(/[\\/]/).pop().toLowerCase();
}

export class CheckpointStack {
  constructor({ retryCap = DEFAULT_RETRY_CAP } = {}) {
    this.retryCap = retryCap;
    this.stack = [];
    this.slots = new Map();
    this.worldRetries = new Map();
    this.retries = 0;
  }

  slotOf(world, slot) {
    const key = `${world}/${slot}`;
    if (!this.slots.has(key)) this.slots.set(key, { slot, world, cap: 0, loads: 0, dropped: "" });
    return this.slots.get(key);
  }

  static left(s) {
    return s.dropped ? 0 : Math.max(0, s.cap - s.loads);
  }

  /** The last checkpoint, or undefined. */
  top() {
    return this.stack[this.stack.length - 1];
  }

  /**
   * A checkpoint line saved its slot. `line` is the index of the line, `tries` the cap of loads of the slot for the run.
   * Returns the log lines.
   */
  saved({ slot, world, line, tries, settings = new Map() }) {
    const s = this.slotOf(world, slot);
    s.cap = tries;
    // The save replaced the file of the slot: an older entry of this slot, also from another world, is gone.
    this.stack = this.stack.filter((c) => c.slot !== slot);
    if (!CheckpointStack.left(s)) {
      if (!s.dropped) s.dropped = "cap used up";
      return [`checkpoint ${slot} (${world}) of line ${line + 1} stays dropped: ${s.loads} of ${s.cap} loads used, ${s.dropped}`];
    }
    this.stack.push({ slot, world, line, loads: 0, settings: new Map(settings), state: s });
    return s.loads ? [`checkpoint ${slot} (${world}) of line ${line + 1} again: ${s.loads} of ${s.cap} loads used, ${CheckpointStack.left(s)} left`] : [];
  }

  /**
   * A line failed: the checkpoint to load, or null. The count of loads of the checkpoint goes up.
   * Returns { cp, lines, capped }: capped is the world whose cap of retries stops the run, else "".
   */
  next() {
    const lines = [];
    while (this.stack.length && !CheckpointStack.left(this.top().state)) {
      const s = this.stack.pop().state;
      if (s.dropped) continue;
      s.dropped = "cap used up";
      lines.push(`checkpoint ${s.slot} (${s.world}) dropped: ${s.loads} of ${s.cap} loads used, ${s.dropped}`);
    }
    const cp = this.top();
    if (!cp) return { cp: null, lines, capped: "" };
    const used = this.worldRetries.get(cp.world) ?? 0;
    if (used >= this.retryCap) {
      lines.push(`retry cap: ${used} of ${this.retryCap} retries in ${cp.world} used: the run fails`);
      return { cp: null, lines, capped: cp.world };
    }
    this.worldRetries.set(cp.world, used + 1);
    this.retries++;
    cp.loads++;
    cp.state.loads++;
    return { cp, lines, capped: "" };
  }

  /** The text after "retry N: load checkpoint S of line L" for the last load of cp. */
  describe(cp) {
    const s = cp.state;
    return `${CheckpointStack.left(s)} tries left there (${cp.world}: load ${s.loads} of ${s.cap} in the run, world retry ${this.worldRetries.get(cp.world)} of ${this.retryCap})`;
  }

  /** The load of cp gave no live player: the slot is dropped. Returns the log lines. */
  noPlayer(cp) {
    const s = cp.state;
    s.dropped = "no live player";
    return [`checkpoint ${s.slot} (${s.world}) dropped: ${s.loads} of ${s.cap} loads used, ${s.dropped}`];
  }

  off() {
    this.stack = [];
  }
}
