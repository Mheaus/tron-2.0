// node --test tools/relay/relay.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import dgram from 'node:dgram';
import net from 'node:net';
import { once } from 'node:events';
import { setTimeout as sleep } from 'node:timers/promises';
import { DEFAULTS, encodeFrame, FrameReader, parseCommandLine, startRelay } from './relay.mjs';

const ORIGIN = 'http://127.0.0.1:38790';

// A game host that sends each packet back.
async function echoHost() {
  const udp = dgram.createSocket('udp4');
  const packets = [];
  udp.on('message', (packet, from) => {
    packets.push({ packet, from });
    udp.send(packet, from.port, from.address);
  });
  udp.bind(0, '127.0.0.1');
  await once(udp, 'listening');
  return { udp, packets, port: udp.address().port };
}

async function setup(t, options = {}) {
  const host = await echoHost();
  const relay = await startRelay({ target: { address: '127.0.0.1', port: host.port }, listenPort: 0, ...options });
  t.after(() => {
    relay.close();
    if (!host.closed) host.udp.close();
  });
  return { host, relay };
}

function maskedFrame(first, payload, declared = payload.length) {
  const header = declared < 126 ? Buffer.from([first, 0x80 | declared]) : Buffer.from([first, 0x80 | 126, declared >> 8, declared & 255]);
  const mask = Buffer.from([1, 2, 3, 4]);
  return Buffer.concat([header, mask, Buffer.from(payload.map((b, i) => b ^ mask[i & 3]))]);
}

// A raw client: it can send what a browser cannot.
async function connect(port, headers = {}) {
  const socket = net.connect(port, '127.0.0.1');
  socket.on('error', () => {});
  const all = { Host: 'x', Upgrade: 'websocket', Connection: 'Upgrade', Origin: ORIGIN,
    'Sec-WebSocket-Version': '13', 'Sec-WebSocket-Key': 'dGhlIHNhbXBsZSBub25jZQ==', ...headers };
  const lines = Object.entries(all).filter(([, v]) => v !== null).map(([k, v]) => `${k}: ${v}`);
  socket.write(`GET / HTTP/1.1\r\n${lines.join('\r\n')}\r\n\r\n`);
  const client = { socket, data: Buffer.alloc(0), ended: false };
  socket.on('data', (d) => { client.data = Buffer.concat([client.data, d]); });
  socket.on('close', () => { client.ended = true; });
  await until(() => client.data.includes('\r\n\r\n'));
  const end = client.data.indexOf('\r\n\r\n') + 4;
  client.head = client.data.subarray(0, end).toString();
  client.status = Number(client.head.split(' ')[1]);
  client.data = client.data.subarray(end);
  return client;
}

async function until(condition, ms = 3000) {
  const end = Date.now() + ms;
  while (!condition()) {
    if (Date.now() > end) throw new Error('timeout');
    await sleep(5);
  }
}

const closeCode = (client) => {
  const i = client.data.lastIndexOf(0x88);
  return i < 0 ? 0 : client.data.readUInt16BE(i + 2);
};

test('a browser WebSocket gets each packet back as one message', async (t) => {
  const { host, relay } = await setup(t, { origins: [ORIGIN] });
  const client = await connect(relay.port);
  assert.equal(client.status, 101);
  assert.match(client.head, /Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK\+xOo=/);
  const small = Buffer.from('small');
  const large = Buffer.alloc(1200, 7);
  client.socket.write(Buffer.concat([maskedFrame(0x82, small), maskedFrame(0x82, large)]));
  await until(() => client.data.length >= 2 + 5 + 4 + 1200);
  assert.deepEqual(client.data, Buffer.concat([encodeFrame(2, small), encodeFrame(2, large)]));
  assert.deepEqual(host.packets.map((p) => p.packet.length), [5, 1200]);
});

test('two browsers have two UDP ports, and each gets only its own packets', async (t) => {
  const { host, relay } = await setup(t);
  const [a, b] = [await connect(relay.port), await connect(relay.port)];
  a.socket.write(maskedFrame(0x82, Buffer.from('a')));
  b.socket.write(maskedFrame(0x82, Buffer.from('b')));
  await until(() => a.data.length && b.data.length);
  assert.equal(a.data.toString('latin1'), '\x82\x01a');
  assert.equal(b.data.toString('latin1'), '\x82\x01b');
  assert.notEqual(host.packets[0].from.port, host.packets[1].from.port);
});

test('a missing, wrong or null origin gets 403 and no packet reaches the host', async (t) => {
  const { host, relay } = await setup(t);
  for (const Origin of [null, 'http://evil.example', 'null', `${ORIGIN}.evil.example`, ORIGIN.toUpperCase()]) {
    const client = await connect(relay.port, { Origin });
    assert.equal(client.status, 403, String(Origin));
    client.socket.write(maskedFrame(0x82, Buffer.from('x')));
  }
  await sleep(50);
  assert.equal(host.packets.length, 0);
  assert.equal(relay.sessions.size, 0);
});

test('bad handshakes get 400, a plain request gets 426', async (t) => {
  const { relay } = await setup(t);
  assert.equal((await connect(relay.port, { 'Sec-WebSocket-Version': '8' })).status, 400);
  assert.equal((await connect(relay.port, { 'Sec-WebSocket-Key': 'short' })).status, 400);
  assert.equal((await fetch(`http://127.0.0.1:${relay.port}/`)).status, 426);
});

test('the connection limit', async (t) => {
  const { relay } = await setup(t, { maxClients: 2 });
  assert.equal((await connect(relay.port)).status, 101);
  const second = await connect(relay.port);
  assert.equal(second.status, 101);
  assert.equal((await connect(relay.port)).status, 503);
  second.socket.destroy();
  await until(() => relay.sessions.size === 1);
  assert.equal((await connect(relay.port)).status, 101);
});

test('bad frames close the connection', async (t) => {
  const { host, relay } = await setup(t);
  const cases = [
    ['no mask', encodeFrame(2, Buffer.from('x')), 1002],
    ['text', maskedFrame(0x81, Buffer.from('x')), 1003],
    ['reserved bit', maskedFrame(0xc2, Buffer.from('x')), 1002],
    ['a size above the limit, before its bytes come', maskedFrame(0x82, Buffer.from('x'), 8193), 1009],
    ['a 64-bit size', Buffer.from([0x82, 0xff, 0, 0, 0, 0]), 1009],
    ['a continuation without a start', maskedFrame(0x80, Buffer.from('x')), 1002],
    ['a long ping', maskedFrame(0x89, Buffer.alloc(126)), 1002],
  ];
  for (const [name, bytes, code] of cases) {
    const client = await connect(relay.port);
    client.socket.write(bytes);
    await until(() => client.ended);
    assert.equal(closeCode(client), code, name);
  }
  assert.equal(host.packets.length, 0);
});

test('fragments and split chunks make one packet, and their sum has the size limit', () => {
  const reader = new FrameReader(8);
  const bytes = Buffer.concat([maskedFrame(0x02, Buffer.from('abc')), maskedFrame(0x89, Buffer.from('p')), maskedFrame(0x80, Buffer.from('def'))]);
  const messages = [];
  for (const byte of bytes) messages.push(...reader.push(Buffer.from([byte])));
  assert.deepEqual(messages.map((m) => [m.opcode, m.payload.toString()]), [[9, 'p'], [2, 'abcdef']]);
  reader.push(maskedFrame(0x02, Buffer.from('12345')));
  assert.throws(() => reader.push(maskedFrame(0x80, Buffer.from('6789'))), /too big/);
});

test('the relay drops packets above the rate, and closes a flood', async (t) => {
  const { host, relay } = await setup(t, { maxPacketsPerSecond: 50, maxRateDrops: 200 });
  const client = await connect(relay.port);
  const frame = maskedFrame(0x82, Buffer.from('x'));
  client.socket.write(Buffer.concat(Array(150).fill(frame)));
  await sleep(100);
  assert.ok(host.packets.length >= 50 && host.packets.length < 70, `${host.packets.length} packets`);
  client.socket.write(Buffer.concat(Array(400).fill(frame)));
  await until(() => client.ended);
  assert.equal(closeCode(client), 1008);
});

test('a browser that does not read loses the oldest packets, and the relay queue stays short', async (t) => {
  const { host, relay } = await setup(t, { maxPacketsPerSecond: 1e6 });
  const client = await connect(relay.port);
  client.socket.write(maskedFrame(0x82, Buffer.from('hello')));
  await until(() => host.packets.length === 1);
  client.socket.pause();
  const { port, address } = host.packets[0].from;
  const [session] = relay.sessions;
  for (let i = 0; i < 6000; i++) {
    const packet = Buffer.alloc(1200);
    packet.writeUInt32BE(i);
    host.udp.send(packet, port, address);
    if (i % 50 === 0) await sleep(1);
  }
  await until(() => session.stats.queueDrops > 0);
  await sleep(50);
  assert.ok(session.queue.length <= DEFAULTS.maxQueuedPackets);
  assert.ok(session.socket.writableLength < DEFAULTS.maxBufferedBytes + 2000);
  const newest = session.queue.at(-1).readUInt32BE(4);
  client.socket.resume();
  await until(() => session.queue.length === 0);
  assert.ok(newest > 5000, `newest ${newest}`);
});

test('silent connections close', async (t) => {
  const { relay } = await setup(t, { idleMs: 200, checkMs: 20 });
  const client = await connect(relay.port);
  client.socket.write(maskedFrame(0x82, Buffer.from('x')));
  await until(() => client.ended);
  assert.equal(closeCode(client), 4000);
});

test('a host that stops closes the connection with a reason', async (t) => {
  const { host, relay } = await setup(t, { refusedMs: 100, checkMs: 20 });
  const client = await connect(relay.port);
  client.socket.write(maskedFrame(0x82, Buffer.from('x')));
  await until(() => host.packets.length === 1);
  host.udp.close();
  host.closed = true;
  const timer = setInterval(() => client.socket.write(maskedFrame(0x82, Buffer.from('x'))), 20);
  await until(() => client.ended);
  clearInterval(timer);
  assert.equal(closeCode(client), 4001);
});

test('a packet from another address does not reach the browser', async (t) => {
  const { host, relay } = await setup(t);
  const client = await connect(relay.port);
  client.socket.write(maskedFrame(0x82, Buffer.from('x')));
  await until(() => client.data.length === 3);
  const stranger = dgram.createSocket('udp4');
  stranger.send(Buffer.from('stranger'), host.packets[0].from.port, '127.0.0.1');
  await sleep(100);
  stranger.close();
  assert.equal(client.data.length, 3);
});

test('the command line', async () => {
  const options = await parseCommandLine(['--target', '127.0.0.1:28000']);
  assert.deepEqual([options.target, options.listenHost, options.listenPort], [{ address: '127.0.0.1', port: 28000 }, '127.0.0.1', 27888]);
  for (const bad of [[], ['--target', 'a:b'], ['--target', '127.0.0.1:99999'], ['--target', '127.0.0.1', '--origin', '*'],
    ['--target', '127.0.0.1', '--origin', 'https://a.example/'], ['--target', '127.0.0.1', '--idle', '0'], ['--target', '127.0.0.1', '--nope']]) {
    await assert.rejects(parseCommandLine(bad), JSON.stringify(bad));
  }
});
