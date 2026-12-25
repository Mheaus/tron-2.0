// Datagrams between the engine Worker and the relay (tools/relay/relay.mjs). One binary WebSocket message is one packet.
// The page owns the WebSocket, because the Worker blocks during a join and a level load. The packets from the relay go
// through a ring in a SharedArrayBuffer, which the blocked Worker can read. The packets of the engine come with postMessage.

// The largest packet that the engine reads (udp_RecvFromSocket).
const MAX_PACKET = 8192;
const SLOTS = 256;
const SLOT_INTS = 3 + MAX_PACKET / 4;
const HEADER_INTS = 3;
// Header: packets written, connection that STATE is about, state.
const WRITTEN = 0, CONNECTION = 1, STATE = 2;
const OPEN = 1, LOST = 2;
// Slot: sequence (odd during a write), connection, size, then the bytes.
const SEQUENCE = 0, SLOT_CONNECTION = 1, SIZE = 2, BYTES = 3;

// Above this amount in the send buffer of the browser, the packets wait in a short queue that drops its oldest one.
const MAX_BUFFERED_BYTES = 16384;
const MAX_QUEUED_PACKETS = 32;
const QUEUE_RETRY_MS = 5;
const CLOSE_EVENT_WAIT_MS = 100;

export function createNetBuffer() {
  return new SharedArrayBuffer((HEADER_INTS + SLOTS * SLOT_INTS) * 4);
}

const slotStart = (index) => HEADER_INTS + (index % SLOTS) * SLOT_INTS;

// Worker side: Module.webNet for the EM_JS functions of web_net.cpp.
export function makeNetBridge(buffer, post) {
  const ints = new Int32Array(buffer);
  const bytes = new Uint8Array(buffer);
  let connection = 0;
  let next = 0;
  return {
    open(host, port) {
      post({ type: 'net', op: 'open', connection: ++connection, host, port });
    },
    close() {
      post({ type: 'net', op: 'close', connection });
    },
    send(packet) {
      post({ type: 'net', op: 'send', connection, packet }, [packet.buffer]);
    },
    receive(heap, address, maxSize) {
      for (;;) {
        const written = Atomics.load(ints, WRITTEN);
        if (next === written) return 0;
        // The page overwrites the oldest packets when the Worker does not read for a long time.
        next = Math.max(next, written - SLOTS + 1);
        const slot = slotStart(next);
        const sequence = 2 * next + 2;
        next++;
        if (Atomics.load(ints, slot + SEQUENCE) !== sequence) continue;
        const size = ints[slot + SIZE];
        if (ints[slot + SLOT_CONNECTION] !== connection || size > maxSize) continue;
        const from = (slot + BYTES) * 4;
        heap.set(bytes.subarray(from, from + size), address);
        if (Atomics.load(ints, slot + SEQUENCE) === sequence) return size;
      }
    },
    wait(timeoutMs) {
      Atomics.wait(ints, WRITTEN, next, timeoutMs);
    },
    isLost: () => Atomics.load(ints, CONNECTION) === connection && Atomics.load(ints, STATE) === LOST,
  };
}

const isLoopback = (host) => host === 'localhost' || /^127(\.\d+){3}$/.test(host);

// Page side.
export class RelayClient {
  constructor(buffer, log) {
    this.ints = new Int32Array(buffer);
    this.bytes = new Uint8Array(buffer);
    this.log = log;
    this.socket = null;
    this.connection = 0;
    this.queue = [];
    this.timer = 0;
  }

  handle(message) {
    if (message.op === 'open') this.open(message);
    else if (message.connection !== this.connection) return;
    else if (message.op === 'send') this.send(message.packet);
    else if (message.op === 'close') this.close();
  }

  setState(state) {
    Atomics.store(this.ints, STATE, state);
    Atomics.store(this.ints, CONNECTION, this.connection);
  }

  open({ connection, host, port }) {
    this.close();
    this.connection = connection;
    this.stats = { sent: 0, received: 0, dropped: 0 };
    // A browser refuses plain ws from an https page, except to the loopback address.
    const scheme = location.protocol === 'https:' && !isLoopback(host) ? 'wss' : 'ws';
    const url = `${scheme}://${host}:${port}`;
    this.log(`net: connecting to the relay ${url}`);
    let socket;
    try {
      socket = new WebSocket(url);
    } catch (e) {
      this.log(`net: ERROR: ${url} is not a relay address (${e.message})`);
      this.setState(LOST);
      return;
    }
    this.socket = socket;
    socket.binaryType = 'arraybuffer';
    socket.onopen = () => {
      if (socket !== this.socket) return;
      this.log('net: connected to the relay');
      this.setState(OPEN);
      this.flush();
    };
    socket.onmessage = ({ data }) => {
      if (socket === this.socket && data instanceof ArrayBuffer) this.receive(new Uint8Array(data));
    };
    const lose = (detail) => {
      if (socket !== this.socket) return;
      this.log(`net: lost the relay ${url} (${detail})`);
      this.setState(LOST);
      this.close();
    };
    socket.onclose = ({ code, reason }) => lose(`code ${code}${reason ? `, ${reason}` : ''}`);
    // For a port that browsers block, WebKit sends an error event and no close event.
    socket.onerror = () => setTimeout(() => {
      if (socket.readyState === WebSocket.CLOSED) lose('refused by the browser');
    }, CLOSE_EVENT_WAIT_MS);
  }

  close() {
    const socket = this.socket;
    if (!socket) return;
    // The last packets tell the host that the player leaves.
    if (socket.readyState === WebSocket.OPEN) for (const packet of this.queue) { socket.send(packet); this.stats.sent++; }
    this.socket = null;
    clearTimeout(this.timer);
    this.timer = 0;
    this.queue = [];
    socket.close();
    const { sent, received, dropped } = this.stats;
    this.log(`net: closed, ${sent} packets sent, ${received} received, ${dropped} dropped before the send`);
  }

  send(packet) {
    if (!this.socket) return;
    this.queue.push(packet);
    if (this.queue.length > MAX_QUEUED_PACKETS) {
      this.queue.shift();
      this.stats.dropped++;
    }
    this.flush();
  }

  flush() {
    clearTimeout(this.timer);
    this.timer = 0;
    if (this.socket?.readyState !== WebSocket.OPEN) return;
    while (this.queue.length && this.socket.bufferedAmount < MAX_BUFFERED_BYTES) {
      this.socket.send(this.queue.shift());
      this.stats.sent++;
    }
    if (this.queue.length) this.timer = setTimeout(() => this.flush(), QUEUE_RETRY_MS);
  }

  receive(packet) {
    if (packet.length > MAX_PACKET) return;
    this.stats.received++;
    const index = this.ints[WRITTEN];
    const slot = slotStart(index);
    Atomics.store(this.ints, slot + SEQUENCE, 2 * index + 1);
    this.ints[slot + SLOT_CONNECTION] = this.connection;
    this.ints[slot + SIZE] = packet.length;
    this.bytes.set(packet, (slot + BYTES) * 4);
    Atomics.store(this.ints, slot + SEQUENCE, 2 * index + 2);
    Atomics.store(this.ints, WRITTEN, index + 1);
    Atomics.notify(this.ints, WRITTEN);
  }
}
