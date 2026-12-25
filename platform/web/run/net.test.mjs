// node --test platform/web/run/net.test.mjs
import { test, beforeEach } from 'node:test';
import assert from 'node:assert/strict';
import { createNetBuffer, makeNetBridge, RelayClient } from './browser/net.mjs';

const sockets = [];
class FakeSocket {
  static OPEN = 1;
  static CLOSED = 3;
  constructor(url) {
    this.url = url;
    this.readyState = 0;
    this.bufferedAmount = 0;
    this.sent = [];
    sockets.push(this);
  }
  send(packet) { this.sent.push(packet[0]); }
  close() { this.readyState = 3; }
  open() { this.readyState = 1; this.onopen(); }
  receive(...bytes) { this.onmessage({ data: new Uint8Array(bytes).buffer }); }
}
globalThis.WebSocket = FakeSocket;

let page, engine;
const heap = new Uint8Array(9000);
const receive = () => {
  const size = engine.receive(heap, 100, 8192);
  return size ? [...heap.subarray(100, 100 + size)] : null;
};
beforeEach(() => {
  globalThis.location = { protocol: 'http:' };
  sockets.length = 0;
  const buffer = createNetBuffer();
  page = new RelayClient(buffer, () => {});
  engine = makeNetBridge(buffer, (message) => page.handle(message));
});

test('packets go both ways in order, one message each', () => {
  engine.open('127.0.0.1', 27888);
  const [socket] = sockets;
  assert.equal(socket.url, 'ws://127.0.0.1:27888');
  engine.send(new Uint8Array([1]));
  engine.send(new Uint8Array([2]));
  assert.deepEqual(socket.sent, []);
  socket.open();
  assert.deepEqual(socket.sent, [1, 2]);
  assert.equal(receive(), null);
  socket.receive(7, 8, 9);
  socket.receive(4);
  assert.deepEqual([receive(), receive(), receive()], [[7, 8, 9], [4], null]);
});

test('an engine that does not read for a long time gets the newest packets', () => {
  engine.open('127.0.0.1', 1);
  sockets[0].open();
  for (let i = 0; i < 1000; i++) sockets[0].receive(i >> 8, i & 255);
  const got = [];
  for (let p = receive(); p; p = receive()) got.push(p[0] * 256 + p[1]);
  assert.equal(got.at(-1), 999);
  assert.equal(got.length, 255);
  assert.deepEqual(got, got.map((_, i) => 745 + i));
});

test('a full send buffer drops the oldest packets', () => {
  engine.open('127.0.0.1', 1);
  sockets[0].open();
  sockets[0].bufferedAmount = 20000;
  for (let i = 0; i < 100; i++) engine.send(new Uint8Array([i]));
  assert.deepEqual(sockets[0].sent, []);
  sockets[0].bufferedAmount = 0;
  engine.send(new Uint8Array([100]));
  assert.deepEqual(sockets[0].sent, Array.from({ length: 32 }, (_, i) => 69 + i));
  engine.close();
});

test('a new connection does not see the packets or the loss of the old one', () => {
  engine.open('127.0.0.1', 1);
  const [old] = sockets;
  old.open();
  old.receive(1);
  old.onclose({ code: 1006, reason: '' });
  assert.equal(engine.isLost(), true);
  engine.open('127.0.0.1', 2);
  assert.equal(engine.isLost(), false);
  old.receive(2);
  sockets[1].open();
  sockets[1].receive(3);
  assert.deepEqual([receive(), receive()], [[3], null]);
  assert.equal(engine.isLost(), false);
});

test('an error without a close event is a loss', async () => {
  engine.open('127.0.0.1', 1);
  sockets[0].onerror();
  sockets[0].readyState = 3;
  await new Promise((r) => setTimeout(r, 200));
  assert.equal(engine.isLost(), true);
});

test('the last packets leave before the close', () => {
  engine.open('127.0.0.1', 1);
  sockets[0].open();
  sockets[0].bufferedAmount = 20000;
  engine.send(new Uint8Array([5]));
  engine.close();
  assert.deepEqual(sockets[0].sent, [5]);
});

test('an https page uses wss, except to the loopback address', () => {
  globalThis.location = { protocol: 'https:' };
  for (const host of ['relay.example', '127.0.0.1', 'localhost', '127.evil.example']) engine.open(host, 1);
  assert.deepEqual(sockets.map((s) => s.url), ['wss://relay.example:1', 'ws://127.0.0.1:1', 'ws://localhost:1', 'wss://127.evil.example:1']);
});
