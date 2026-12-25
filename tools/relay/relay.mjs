#!/usr/bin/env node
// Lets the browser version join a multiplayer game: it passes packets between WebSocket and the UDP port of one game host.
//   node tools/relay/relay.mjs --target <host>[:27888] [options]
// See docs/browser.md, "Join a multiplayer game".
import crypto from 'node:crypto';
import dgram from 'node:dgram';
import dns from 'node:dns/promises';
import http from 'node:http';
import { parseArgs } from 'node:util';
import { realpathSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

const USAGE = `usage: relay.mjs --target <host>[:port] [options]
  --target <host>[:port]   the game host; the relay sends to this address only (default port 27888)
  --listen <ip>[:port]     where the browser connects (default 127.0.0.1:27888)
  --origin <origin>        a page that can use the relay, for example https://tron.example (repeat it for more pages;
                           default: the local page servers on ports 38790 and 8080)
  --max-clients <n>        default 16
  --idle <seconds>         closes a connection when one side is silent for this time (default 120)`;

export const DEFAULTS = {
  listenHost: '127.0.0.1',
  listenPort: 27888,
  origins: ['http://127.0.0.1:38790', 'http://localhost:38790', 'http://127.0.0.1:8080', 'http://localhost:8080'],
  maxClients: 16,
  // The engine reads at most 8192 bytes (udp_RecvFromSocket).
  maxPacketBytes: 8192,
  maxPacketsPerSecond: 500,
  maxBytesPerSecond: 512 * 1024,
  // After this many packets above the rate in one connection, the relay closes it.
  maxRateDrops: 5000,
  idleMs: 120000,
  // A connection that gets no packet from the host closes earlier: it is not a game.
  firstAnswerMs: 15000,
  // The host computer answers "port unreachable" for this time: the game ended.
  refusedMs: 5000,
  handshakeMs: 5000,
  checkMs: 1000,
  // Above this amount in the socket, the packets wait in a queue that drops its oldest one.
  maxBufferedBytes: 16384,
  maxQueuedPackets: 64,
};

const WEBSOCKET_GUID = '258EAFA5-E914-47DA-95CA-C5AB0DC85B11';
const OPCODE = { continuation: 0, text: 1, binary: 2, close: 8, ping: 9, pong: 10 };
const CLOSE = { normal: 1000, protocol: 1002, unsupported: 1003, policy: 1008, tooBig: 1009, idle: 4000, hostGone: 4001 };

export function encodeFrame(opcode, payload) {
  const n = payload.length;
  const header = Buffer.alloc(n < 126 ? 2 : 4);
  header[0] = 0x80 | opcode;
  if (n < 126) header[1] = n;
  else {
    header[1] = 126;
    header.writeUInt16BE(n, 2);
  }
  return Buffer.concat([header, payload]);
}

export class FrameError extends Error {
  constructor(code, message) {
    super(message);
    this.code = code;
  }
}

// Reads the frames of a client (RFC 6455). It checks the size in the header before it keeps the bytes of the frame.
export class FrameReader {
  constructor(maxBytes) {
    this.maxBytes = maxBytes;
    this.pending = Buffer.alloc(0);
    this.fragments = null;
    this.fragmentBytes = 0;
  }

  // Returns the complete messages of this chunk: { opcode, payload }.
  push(chunk) {
    let data = this.pending.length ? Buffer.concat([this.pending, chunk]) : chunk;
    const messages = [];
    for (;;) {
      const frame = this.readFrame(data);
      if (!frame) break;
      data = data.subarray(frame.end);
      const message = this.addFrame(frame);
      if (message) messages.push(message);
    }
    this.pending = Buffer.from(data);
    return messages;
  }

  readFrame(data) {
    if (data.length < 2) return null;
    const final = (data[0] & 0x80) !== 0;
    const opcode = data[0] & 0x0f;
    if (data[0] & 0x70) throw new FrameError(CLOSE.protocol, 'reserved bits');
    if (!(data[1] & 0x80)) throw new FrameError(CLOSE.protocol, 'frame without mask');
    let size = data[1] & 0x7f;
    let offset = 2;
    if (opcode >= 8 && (!final || size > 125)) throw new FrameError(CLOSE.protocol, 'bad control frame');
    if (size === 127) throw new FrameError(CLOSE.tooBig, 'message too big');
    if (size === 126) {
      if (data.length < 4) return null;
      size = data.readUInt16BE(2);
      offset = 4;
    }
    if (size + this.fragmentBytes > this.maxBytes) throw new FrameError(CLOSE.tooBig, 'message too big');
    const end = offset + 4 + size;
    if (data.length < end) return null;
    const mask = data.subarray(offset, offset + 4);
    const payload = Buffer.from(data.subarray(offset + 4, end));
    for (let i = 0; i < size; i++) payload[i] ^= mask[i & 3];
    return { final, opcode, payload, end };
  }

  addFrame({ final, opcode, payload }) {
    if (opcode >= 8) return { opcode, payload };
    if (opcode === OPCODE.text) throw new FrameError(CLOSE.unsupported, 'binary messages only');
    if (opcode !== OPCODE.binary && opcode !== OPCODE.continuation) throw new FrameError(CLOSE.protocol, 'unknown opcode');
    if ((opcode === OPCODE.continuation) !== (this.fragments !== null)) throw new FrameError(CLOSE.protocol, 'bad fragment order');
    if (final && !this.fragments) return { opcode, payload };
    this.fragments ??= [];
    this.fragments.push(payload);
    this.fragmentBytes += payload.length;
    if (this.fragments.length > 64) throw new FrameError(CLOSE.protocol, 'too many fragments');
    if (!final) return null;
    const whole = Buffer.concat(this.fragments);
    this.fragments = null;
    this.fragmentBytes = 0;
    return { opcode: OPCODE.binary, payload: whole };
  }
}

// A token bucket that holds one second of traffic.
class RateLimit {
  constructor(perSecond, now) {
    this.perSecond = perSecond;
    this.tokens = perSecond;
    this.last = now;
  }

  refill(now) {
    this.tokens = Math.min(this.perSecond, this.tokens + ((now - this.last) / 1000) * this.perSecond);
    this.last = now;
  }
}

// One browser: a WebSocket and a UDP socket of its own, so the game host sees one address for each player.
class Session {
  constructor(relay, id, socket) {
    const now = performance.now();
    this.relay = relay;
    this.options = relay.options;
    this.id = id;
    this.socket = socket;
    this.reader = new FrameReader(this.options.maxPacketBytes);
    this.packets = new RateLimit(this.options.maxPacketsPerSecond, now);
    this.bytes = new RateLimit(this.options.maxBytesPerSecond, now);
    this.queue = [];
    this.closed = false;
    this.started = now;
    this.lastClient = now;
    this.lastHost = now;
    this.refusedSince = 0;
    this.stats = { toHost: 0, toClient: 0, rateDrops: 0, queueDrops: 0 };

    this.udp = dgram.createSocket('udp4');
    this.udpReady = false;
    this.udp.on('error', (e) => this.onUdpError(e));
    this.udp.on('message', (packet) => this.fromHost(packet));
    // A connected UDP socket takes packets from the target only.
    this.udp.connect(relay.target.port, relay.target.address, () => {
      this.udpReady = true;
    });

    socket.setNoDelay(true);
    socket.setTimeout(0);
    socket.on('data', (chunk) => this.fromClient(chunk));
    socket.on('error', (e) => this.close(CLOSE.normal, `socket error ${e.code}`));
    // The HTTP server allows half-open sockets, so a browser that dies gives 'end' and not 'close'.
    socket.on('end', () => this.close(CLOSE.normal, 'the browser left'));
    socket.on('close', () => this.close(CLOSE.normal, 'the browser left'));
  }

  fromClient(chunk) {
    if (this.closed) return;
    let messages;
    try {
      messages = this.reader.push(chunk);
    } catch (e) {
      if (!(e instanceof FrameError)) throw e;
      this.close(e.code, e.message);
      return;
    }
    const now = performance.now();
    this.packets.refill(now);
    this.bytes.refill(now);
    for (const { opcode, payload } of messages) {
      if (this.closed) return;
      if (this.packets.tokens < 1 || this.bytes.tokens < payload.length) {
        if (++this.stats.rateDrops > this.options.maxRateDrops) this.close(CLOSE.policy, 'too many packets');
        continue;
      }
      this.packets.tokens -= 1;
      this.bytes.tokens -= payload.length;
      if (opcode === OPCODE.close) this.close(CLOSE.normal, 'the browser left');
      else if (opcode === OPCODE.ping) this.write(encodeFrame(OPCODE.pong, payload));
      else if (opcode === OPCODE.binary && payload.length) this.toHost(payload, now);
    }
  }

  toHost(packet, now) {
    this.lastClient = now;
    if (!this.udpReady) return;
    this.stats.toHost++;
    this.udp.send(packet, (e) => {
      if (e) this.onUdpError(e);
    });
  }

  fromHost(packet) {
    if (this.closed || packet.length > this.options.maxPacketBytes) return;
    this.lastHost = performance.now();
    this.refusedSince = 0;
    this.answered = true;
    this.queue.push(encodeFrame(OPCODE.binary, packet));
    if (this.queue.length > this.options.maxQueuedPackets) {
      this.queue.shift();
      this.stats.queueDrops++;
    }
    this.flush();
  }

  flush() {
    while (this.queue.length && !this.closed && this.socket.writableLength < this.options.maxBufferedBytes) {
      this.stats.toClient++;
      this.write(this.queue.shift());
    }
  }

  write(frame) {
    this.socket.write(frame, () => this.flush());
  }

  onUdpError(e) {
    if (this.closed) return;
    // The game can come back on the same port, so one refused packet does not end the connection.
    if (e.code === 'ECONNREFUSED') this.refusedSince ||= performance.now();
    else this.close(CLOSE.hostGone, `UDP error ${e.code}`);
  }

  check(now) {
    const { idleMs, firstAnswerMs, refusedMs } = this.options;
    if (this.refusedSince && now - this.refusedSince > refusedMs) this.close(CLOSE.hostGone, 'the game host does not answer');
    else if (!this.answered && now - this.started > firstAnswerMs) this.close(CLOSE.idle, 'no answer from the game host');
    else if (now - this.lastClient > idleMs) this.close(CLOSE.idle, 'the browser is silent');
    else if (now - this.lastHost > idleMs) this.close(CLOSE.idle, 'the game host is silent');
  }

  close(code, reason) {
    if (this.closed) return;
    this.closed = true;
    this.queue = [];
    if (this.socket.writable) {
      const payload = Buffer.alloc(2 + Buffer.byteLength(reason));
      payload.writeUInt16BE(code, 0);
      payload.write(reason, 2);
      this.socket.end(encodeFrame(OPCODE.close, payload));
    }
    // A browser that does not read must not keep the socket.
    setTimeout(() => this.socket.destroy(), 1000).unref();
    this.udp.close();
    this.relay.sessions.delete(this);
    const { toHost, toClient, rateDrops, queueDrops } = this.stats;
    const seconds = ((performance.now() - this.started) / 1000).toFixed(0);
    this.relay.log(`client ${this.id}: closed after ${seconds} s (${reason}): ${toHost} packets to the host, ${toClient} to the browser, `
      + `dropped ${rateDrops} above the rate and ${queueDrops} in the queue`);
  }
}

function refuse(socket, status, reason) {
  socket.on('error', () => {});
  socket.end(`HTTP/1.1 ${status} ${http.STATUS_CODES[status]}\r\nConnection: close\r\nContent-Type: text/plain\r\n\r\n${reason}\n`, () => socket.destroy());
}

// options: target { address, port } and any key of DEFAULTS. Returns { port, sessions, close }.
export async function startRelay(options) {
  const relay = { sessions: new Set(), target: options.target, log: options.log ?? (() => {}), options: { ...DEFAULTS, ...options } };
  const { origins, maxClients, listenHost, listenPort, handshakeMs, checkMs } = relay.options;
  let nextId = 1;
  let refusals = 0;

  const server = http.createServer({ headersTimeout: handshakeMs, requestTimeout: handshakeMs, connectionsCheckingInterval: 1000, maxHeaderSize: 8192 },
    (req, res) => {
      res.writeHead(426, { Connection: 'close', 'Content-Type': 'text/plain' }).end('This is a WebSocket relay.\n');
    });
  // Connections in the handshake count too.
  server.maxConnections = maxClients + 16;

  server.on('upgrade', (req, socket, head) => {
    const key = req.headers['sec-websocket-key'] ?? '';
    const origin = req.headers.origin;
    let refusal = null;
    if (!origins.includes(origin)) refusal = [403, 'This origin cannot use the relay.'];
    else if (req.method !== 'GET' || req.headers.upgrade?.toLowerCase() !== 'websocket' || req.headers['sec-websocket-version'] !== '13'
      || !/^[A-Za-z0-9+/]{22}==$/.test(key)) refusal = [400, 'Bad WebSocket request.'];
    else if (relay.sessions.size >= maxClients) refusal = [503, 'The relay is full.'];
    if (refusal) {
      refuse(socket, ...refusal);
      // Anyone can send these requests, so the log stops after the first ones.
      if (++refusals <= 100) relay.log(`refused a connection from ${socket.remoteAddress}, origin ${JSON.stringify((origin ?? 'none').slice(0, 100))}: ${refusal[1]}`);
      if (refusals === 100) relay.log('no more refusals in this log');
      return;
    }
    const accept = crypto.createHash('sha1').update(key + WEBSOCKET_GUID).digest('base64');
    socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
    const session = new Session(relay, nextId++, socket);
    relay.sessions.add(session);
    relay.log(`client ${session.id}: connected from ${socket.remoteAddress}, origin ${origin} (${relay.sessions.size} of ${maxClients})`);
    if (head.length) session.fromClient(head);
  });

  const timer = setInterval(() => {
    const now = performance.now();
    for (const session of [...relay.sessions]) session.check(now);
  }, checkMs);

  await new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(listenPort, listenHost, resolve);
  });
  return {
    port: server.address().port,
    sessions: relay.sessions,
    close() {
      clearInterval(timer);
      for (const session of [...relay.sessions]) session.close(1001, 'the relay stops');
      server.close();
    },
  };
}

function parseAddress(text, defaultPort, name) {
  const match = /^([^:\s]+)(?::(\d{1,5}))?$/.exec(text);
  const port = Number(match?.[2] ?? defaultPort);
  if (!match || port < 1 || port > 65535) throw new Error(`--${name}: "${text}" is not <host>[:port]`);
  return { host: match[1], port };
}

function parseCount(text, name) {
  const value = Number(text);
  if (!Number.isInteger(value) || value < 1) throw new Error(`--${name}: "${text}" is not a positive whole number`);
  return value;
}

function parseOrigin(text) {
  const origin = URL.canParse(text) ? new URL(text).origin : 'null';
  if (origin !== text) throw new Error(`--origin: "${text}" is not an origin such as https://tron.example or http://127.0.0.1:8080`);
  return origin;
}

export async function parseCommandLine(argv) {
  const text = { type: 'string' };
  const { values } = parseArgs({
    args: argv,
    options: { target: text, listen: text, origin: { type: 'string', multiple: true }, 'max-clients': text, idle: text },
  });
  if (!values.target) throw new Error('--target is missing');
  const target = parseAddress(values.target, 27888, 'target');
  const listen = parseAddress(values.listen ?? DEFAULTS.listenHost, DEFAULTS.listenPort, 'listen');
  const { address } = await dns.lookup(target.host, { family: 4 });
  return {
    target: { address, port: target.port },
    listenHost: listen.host,
    listenPort: listen.port,
    origins: values.origin?.map(parseOrigin) ?? DEFAULTS.origins,
    maxClients: values['max-clients'] ? parseCount(values['max-clients'], 'max-clients') : DEFAULTS.maxClients,
    idleMs: values.idle ? parseCount(values.idle, 'idle') * 1000 : DEFAULTS.idleMs,
  };
}

async function main() {
  const log = (line) => console.log(`${new Date().toISOString()} relay: ${line}`);
  let options;
  try {
    options = await parseCommandLine(process.argv.slice(2));
  } catch (e) {
    console.error(`relay: ${e.message}\n${USAGE}`);
    process.exit(2);
  }
  const relay = await startRelay({ ...options, log });
  log(`ws://${options.listenHost}:${relay.port} -> udp ${options.target.address}:${options.target.port}, pages: ${options.origins.join(' ')}`);
  if (!/^127\.|^localhost$/.test(options.listenHost)) log('WARNING: other computers can connect to this relay');
  const stop = () => {
    relay.close();
    setTimeout(() => process.exit(0), 200);
  };
  process.on('SIGINT', stop);
  process.on('SIGTERM', stop);
}

if (process.argv[1] && realpathSync(process.argv[1]) === fileURLToPath(import.meta.url)) await main();
