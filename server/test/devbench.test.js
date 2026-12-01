import { test, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import http from 'node:http';
import { startFakeDevbench } from './fake-devbench.js';
import { findDevbench, health, readEvents, post } from '../src/devbench.js';

const closers = [];
const track = (s) => { closers.push(() => s.close()); return s; };
afterEach(async () => {
  while (closers.length) await closers.pop()();
});

test('findDevbench skips a wrong exe on 8920 and finds Skyrim on 8921', async () => {
  track(await startFakeDevbench({ port: 8920, exe: 'C:\\x\\SkyrimVR.exe' }));
  track(await startFakeDevbench({ port: 8921 }));
  assert.equal(await findDevbench(), 'http://127.0.0.1:8921');
});

test('findDevbench accepts a bare file name as devbench really reports it', async () => {
  track(await startFakeDevbench({ port: 8920, exe: 'SkyrimSE.exe' }));
  assert.equal(await findDevbench(), 'http://127.0.0.1:8920');
});

test('findDevbench returns null when nothing answers', async () => {
  assert.equal(await findDevbench({ ports: [8928, 8929] }), null);
});

test('findDevbench skips a listener that answers non-JSON', async () => {
  const plain = http.createServer((req, res) => { res.end('hi'); });
  await new Promise((r) => plain.listen(8920, '127.0.0.1', r));
  closers.push(() => new Promise((r) => { plain.close(() => r()); plain.closeAllConnections(); }));
  track(await startFakeDevbench({ port: 8921 }));
  assert.equal(await findDevbench(), 'http://127.0.0.1:8921');
});

test('readEvents returns only claudechat.message events after the cursor', async () => {
  const game = track(await startFakeDevbench({ port: 8921 }));
  game.emit('menu', { x: 1 });
  game.emit('claudechat.message', { id: 1, text: 'hi', sentAt: 5 });
  const { events, cursor } = await readEvents(game.url, 0);
  assert.deepEqual(events, [{ id: 1, text: 'hi', sentAt: 5, choice: false }]);
  assert.deepEqual((await readEvents(game.url, cursor)).events, []);
});

test('post returns the accepted instance and health returns the pid', async () => {
  const game = track(await startFakeDevbench({ port: 8921 }));
  assert.deepEqual(await post(game.url, { role: 'status', text: 'ready', server: 'A' }), { accepted: 'A' });
  assert.deepEqual(game.toolCalls, [{ role: 'status', text: 'ready', server: 'A' }]);
  assert.equal((await health(game.url)).pid, 1000);
});

test('post rejects with code GAME_UNREACHABLE when the game is gone', async () => {
  await assert.rejects(
    post('http://127.0.0.1:8929', { role: 'status', text: 'x', server: 'A' }),
    { code: 'GAME_UNREACHABLE' },
  );
});

test('readEvents re-reads from 0 when the game restarted and seq reset', async () => {
  const game = track(await startFakeDevbench({ port: 8921 }));
  game.emit('claudechat.message', { id: 1, text: 'after restart', sentAt: 9 });
  const { events, cursor } = await readEvents(game.url, 50);
  assert.deepEqual(events, [{ id: 1, text: 'after restart', sentAt: 9, choice: false }]);
  assert.equal(cursor, 1);
});

test('readEvents rejects with GAME_UNREACHABLE on a body without an events array', async () => {
  const game = track(await startFakeDevbench({ port: 8921 }));
  game.setEventsBody({ headSeq: 3 });
  await assert.rejects(readEvents(game.url, 0), { code: 'GAME_UNREACHABLE' });
  game.setEventsBody({ headSeq: 3, events: 'nope' });
  await assert.rejects(readEvents(game.url, 0), { code: 'GAME_UNREACHABLE' });
});

test('readEvents skips an event whose data is null or not an object', async () => {
  const game = track(await startFakeDevbench({ port: 8921 }));
  game.setEventsBody({
    headSeq: 3,
    events: [
      { seq: 1, topic: 'claudechat.message', data: null },
      { seq: 2, topic: 'claudechat.message', data: 'text' },
      { seq: 3, topic: 'claudechat.message', data: { id: 1, text: 'ok', sentAt: 5 } },
    ],
  });
  const { events } = await readEvents(game.url, 0);
  assert.deepEqual(events, [{ id: 1, text: 'ok', sentAt: 5, choice: false }]);
});

test('post rejects with TOOL_ERROR and the status on a non-2xx reply', async () => {
  const game = track(await startFakeDevbench({ port: 8921 }));
  game.setToolStatus(500);
  game.setToolResult(() => ({ error: 'boom' }));
  await assert.rejects(
    post(game.url, { role: 'status', text: 'x', server: 'A' }),
    (e) => e.code === 'TOOL_ERROR' && e.status === 500 && /boom/.test(e.message),
  );
});

test('post rejects with TOOL_ERROR when a 2xx body lacks a string accepted', async () => {
  const game = track(await startFakeDevbench({ port: 8921 }));
  game.setToolResult(() => ({ nope: true }));
  await assert.rejects(post(game.url, { role: 'status', text: 'x', server: 'A' }), { code: 'TOOL_ERROR' });
});

test('readEvents skips events whose id, text or sentAt are missing or the wrong type', async () => {
  const game = track(await startFakeDevbench({ port: 8921 }));
  const m = (seq, data) => ({ seq, topic: 'claudechat.message', data });
  game.setEventsBody({
    headSeq: 5,
    events: [m(1, {}), m(2, { id: 1, text: 'a' }), m(3, { id: '2', text: 'a', sentAt: 1 }),
      m(4, { id: 3, text: 7, sentAt: 1 }), m(5, { id: 4, text: 'ok', sentAt: 1 })],
  });
  assert.deepEqual((await readEvents(game.url, 0)).events, [{ id: 4, text: 'ok', sentAt: 1, choice: false }]);
});
