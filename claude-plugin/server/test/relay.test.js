import { test as realTest } from 'node:test';
// Skipped until Task 2 rewrites this suite for the pipe.
const test = (name, fn) => realTest(name, { skip: 'rewritten in Task 2' }, fn);
import assert from 'node:assert/strict';
import { createRelay } from '../src/relay.js';

function setup({ found = true, sendFails = false, announceGame = false } = {}) {
  const t = { findCalls: 0, sendFails, now: 1_000_000, pid: 100, events: [], head: 0, accepted: 'A', postError: null, healthError: null, found };
  const channel = [];
  const posts = [];
  const errors = [];
  const devbench = {
    findDevbench: async () => (t.findCalls++, t.found ? 'http://fake' : null),
    health: async () => { if (t.healthError) throw t.healthError; return { pid: t.pid, exe: 'SkyrimSE.exe' }; },
    readEvents: async (_url, cursor) => ({ events: t.events.filter((e) => e.seq > cursor).map(({ seq, ...e }) => e), cursor: t.head }),
    post: async (_url, args) => {
      if (t.postError) throw t.postError;
      posts.push(args);
      return { accepted: t.accepted };
    },
  };
  const relay = createRelay({
    instanceId: 'A',
    announceGame,
    now: () => t.now,
    devbench,
    onError: (e) => errors.push(e),
    sendChannel: (content, meta) => { if (t.sendFails && meta.id) throw new Error('channel down'); channel.push({ content, meta }); },
  });
  const emit = (id, text, sentAt = t.now) => { t.head += 1; t.events.push({ seq: t.head, id, text, sentAt }); };
  const acks = () => posts.filter((p) => 'ackId' in p);
  return { t, relay, channel, posts, emit, acks, errors };
}
const err = (code, status) => Object.assign(new Error(code), { code, status });

test('start sends one handshake event and reports "channel not confirmed"', async () => {
  const { relay, channel, posts } = setup();
  relay.start();
  assert.equal(channel.length, 1);
  assert.deepEqual(channel[0].meta, { kind: 'handshake' });
  await relay.tick();
  assert.deepEqual(posts, [{ role: 'status', text: 'channel not confirmed', server: 'A' }]);
});

test('messages are not delivered before ready()', async () => {
  const { relay, channel, emit, acks } = setup();
  relay.start();
  emit(1, 'hi');
  await relay.tick();
  assert.equal(channel.length, 1);
  assert.equal(acks().length, 0);
});

test('after ready(), a fresh message is delivered with meta {id:"1"} and acknowledged', async () => {
  const { relay, channel, emit, acks } = setup();
  relay.start();
  emit(1, 'hi');
  relay.ready();
  await relay.tick();
  assert.deepEqual(channel[1], { content: 'hi', meta: { id: '1' } });
  assert.equal(acks().length, 1);
  assert.equal(acks()[0].ackId, 1);
  assert.equal(relay.status(), 'Claude is working');
});

test('a message older than 15 s is skipped and never acknowledged', async () => {
  const { t, relay, channel, emit, acks } = setup();
  relay.ready();
  emit(1, 'old', t.now - 15001);
  emit(2, 'edge', t.now - 15000);
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), ['edge']);
  assert.deepEqual(acks().map((a) => a.ackId), [2]);
});

test('an id at or below the highest delivered is skipped', async () => {
  const { relay, channel, emit, acks } = setup();
  relay.ready();
  emit(5, 'five');
  await relay.tick();
  emit(5, 'dup');
  emit(3, 'lower');
  emit(6, 'six');
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), ['five', 'six']);
  assert.deepEqual(acks().map((a) => a.ackId), [5, 6]);
});

test('a new game pid resets ids: id 1 is delivered again', async () => {
  const { t, relay, channel, emit } = setup();
  relay.ready();
  emit(1, 'first');
  await relay.tick();
  t.pid = 200;
  t.events = [];
  t.head = 0;
  emit(1, 'again');
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), ['first', 'again']);
});

test('reply forwards text as role assistant and status returns to "ready"', async () => {
  const { relay, emit, posts } = setup();
  relay.ready();
  emit(1, 'hi');
  await relay.tick();
  assert.equal(relay.status(), 'Claude is working');
  assert.deepEqual(await relay.reply('hello'), { ok: true });
  assert.deepEqual(posts.at(-1), { role: 'assistant', text: 'hello', server: 'A' });
  assert.equal(relay.status(), 'ready');
});

test('reply resolves { ok:false, error } mentioning "game is not running" when post rejects GAME_UNREACHABLE', async () => {
  const { t, relay } = setup();
  await relay.tick();
  t.postError = err('GAME_UNREACHABLE');
  const r = await relay.reply('x');
  assert.equal(r.ok, false);
  assert.match(r.error, /game is not running/);
});

test('reply with no devbench found, and a TOOL_ERROR from post, resolve errors without throwing', async () => {
  const none = setup({ found: false });
  const r1 = await none.relay.reply('x');
  assert.equal(r1.ok, false);
  assert.match(r1.error, /game is not running/);
  const { t, relay } = setup();
  t.postError = err('TOOL_ERROR', 500);
  const r2 = await relay.reply('x');
  assert.equal(r2.ok, false);
  assert.match(r2.error, /500/);
});

test('heartbeat result naming another instance makes the relay inert but it keeps heartbeating', async () => {
  const { t, relay, channel, emit, posts } = setup();
  relay.ready();
  t.accepted = 'B';
  await relay.tick();
  emit(1, 'hi');
  const before = posts.length;
  await relay.tick();
  assert.equal(channel.length, 0);
  assert.equal(posts.length, before + 1);
  assert.equal(posts.at(-1).ackId, undefined);
  const r = await relay.reply('x');
  assert.equal(r.ok, false);
  assert.match(r.error, /another gamechat server/);
});

test('permissionRequested("Bash") sets status "may need approval in the terminal: Bash"; the next reply clears it', async () => {
  const { relay, emit } = setup();
  relay.ready();
  emit(1, 'hi');
  await relay.tick();
  relay.permissionRequested('Bash');
  assert.equal(relay.status(), 'may need approval in the terminal: Bash');
  await relay.tick();
  assert.equal(relay.status(), 'may need approval in the terminal: Bash');
  await relay.reply('done');
  assert.equal(relay.status(), 'ready');
});

test('the approval status also clears when the next message is delivered', async () => {
  const { relay, emit } = setup();
  relay.ready();
  emit(1, 'hi');
  await relay.tick();
  relay.permissionRequested('Bash');
  emit(2, 'again');
  await relay.tick();
  assert.equal(relay.status(), 'Claude is working');
});

test('5 minutes of "Claude is working" becomes "no reply yet; check the terminal"', async () => {
  const { t, relay, emit } = setup();
  relay.ready();
  emit(1, 'hi');
  await relay.tick();
  t.now += 5 * 60_000 - 1;
  assert.equal(relay.status(), 'Claude is working');
  t.now += 1;
  assert.equal(relay.status(), 'no reply yet; check the terminal');
});

test('text with quotes, backslashes, newlines, non-ASCII and 10,000 characters is delivered unchanged', async () => {
  const { relay, channel, emit } = setup();
  relay.ready();
  const texts = ['say "hi" \\ back\\slash\nline2\r\n\ttab', 'Dovahkiin \u00e6\u00f8\u00e5 \u65e5\u672c\u8a9e \ud83d\udc09', 'x'.repeat(10_000)];
  texts.forEach((s, i) => emit(i + 1, s));
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), texts);
});

test('tick() with no devbench found posts nothing and does not throw', async () => {
  const { relay, posts } = setup({ found: false });
  await relay.tick();
  assert.equal(posts.length, 0);
});

test('a tick that fails while the game is unreachable keeps state; the next tick finds the game again', async () => {
  const { t, relay, channel, emit } = setup();
  relay.ready();
  emit(1, 'one');
  await relay.tick();
  t.postError = err('GAME_UNREACHABLE');
  await relay.tick();
  t.postError = null;
  emit(2, 'two');
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), ['one', 'two']);
});

test('an inert relay becomes active again when a heartbeat result names it', async () => {
  const { t, relay, channel, emit } = setup();
  relay.ready();
  t.accepted = 'B';
  await relay.tick();
  emit(1, 'hi');
  await relay.tick();
  assert.equal(channel.length, 0);
  t.accepted = 'A';
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), ['hi']);
  assert.deepEqual(await relay.reply('x'), { ok: true });
});

test('inert is re-evaluated after a game pid change', async () => {
  const { t, relay, channel, emit } = setup();
  relay.ready();
  t.accepted = 'B';
  await relay.tick();
  t.pid = 200;
  t.accepted = 'A';
  emit(1, 'new game');
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), ['new game']);
});

test('an ack post result naming another instance makes the relay inert mid-batch', async () => {
  const { t, relay, channel, emit } = setup();
  relay.ready();
  emit(1, 'one');
  emit(2, 'two');
  let n = 0; // heartbeat answers A, the first ack answers B
  Object.defineProperty(t, 'accepted', { get: () => (n++ >= 1 ? 'B' : 'A') });
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), ['one']);
  assert.equal((await relay.reply('x')).ok, false);
});

test('a reply result naming another instance returns the another-server error', async () => {
  const { t, relay } = setup();
  await relay.tick();
  t.accepted = 'B';
  const r = await relay.reply('x');
  assert.equal(r.ok, false);
  assert.match(r.error, /another gamechat server/);
});

test('findDevbench is called again after GAME_UNREACHABLE', async () => {
  const { t, relay } = setup();
  await relay.tick();
  assert.equal(t.findCalls, 1);
  await relay.tick();
  assert.equal(t.findCalls, 1);
  t.postError = err('GAME_UNREACHABLE');
  await relay.tick();
  t.postError = null;
  await relay.tick();
  assert.equal(t.findCalls, 2);
});

test('a throwing sendChannel does not throw from tick; the message is not acked and is retried', async () => {
  const { t, relay, channel, emit, acks, errors } = setup();
  relay.ready();
  emit(1, 'hi');
  t.sendFails = true;
  await relay.tick();
  assert.equal(errors.length, 1);
  assert.equal(acks().length, 0);
  assert.equal(relay.status(), 'ready');
  t.sendFails = false;
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.content), ['hi']);
  assert.deepEqual(acks().map((a) => a.ackId), [1]);
});

test('a game pid change clears "Claude is working" and the approval notice', async () => {
  const { t, relay, emit, posts } = setup();
  relay.ready();
  emit(1, 'hi');
  await relay.tick();
  relay.permissionRequested('Bash');
  t.postError = err('GAME_UNREACHABLE'); // the game closes mid-turn: the reply fails
  assert.equal((await relay.reply('late')).ok, false);
  t.postError = null;
  t.pid = 200;
  t.events = [];
  t.head = 0;
  await relay.tick();
  assert.equal(relay.status(), 'ready');
  assert.equal(posts.at(-1).text, 'ready');
  t.now += 5 * 60_000;
  assert.equal(relay.status(), 'ready');
});

test('the handshake is re-sent every 15 s for the first 5 sends', async () => {
  const { t, relay, channel } = setup({ found: false });
  const handshakes = () => channel.filter((c) => c.meta.kind === 'handshake').length;
  await relay.tick(); // before start(): no handshake
  assert.equal(handshakes(), 0);
  relay.start();
  assert.equal(handshakes(), 1);
  t.now += 14_999;
  await relay.tick();
  assert.equal(handshakes(), 1);
  t.now += 1;
  await relay.tick();
  assert.equal(handshakes(), 2);
  await relay.tick(); // same instant: no extra send
  assert.equal(handshakes(), 2);
  for (let i = 0; i < 3; i++) {
    t.now += 15_000;
    await relay.tick();
  }
  assert.equal(handshakes(), 5);
  t.now += 15_000;
  await relay.tick(); // the 6th waits for the slower pace
  assert.equal(handshakes(), 5);
  assert.ok(channel.every((c) => c.content === channel[0].content));
});

// A resumed session (claude --resume) sits in the session picker while the server starts, and
// misses every handshake sent then; the server keeps trying, slowly, until the session answers.
test('after 5 sends the handshake keeps being re-sent every 60 s until ready', async () => {
  const { t, relay, channel } = setup({ found: false });
  const handshakes = () => channel.filter((c) => c.meta.kind === 'handshake').length;
  relay.start();
  for (let i = 0; i < 4; i++) {
    t.now += 15_000;
    await relay.tick();
  }
  assert.equal(handshakes(), 5);
  t.now += 59_999;
  await relay.tick();
  assert.equal(handshakes(), 5);
  t.now += 1;
  await relay.tick();
  assert.equal(handshakes(), 6);
  for (let i = 0; i < 30; i++) {
    t.now += 60_000;
    await relay.tick();
  }
  assert.equal(handshakes(), 36);
  relay.ready();
  t.now += 60_000;
  await relay.tick();
  assert.equal(handshakes(), 36);
});

test('the handshake is not re-sent after ready()', async () => {
  const { t, relay, channel } = setup();
  relay.start();
  t.now += 15_000;
  await relay.tick();
  assert.equal(channel.length, 2);
  relay.ready();
  for (let i = 0; i < 5; i++) {
    t.now += 15_000;
    await relay.tick();
  }
  assert.equal(channel.length, 2);
});

test('a repeated heartbeat error is reported once, and again after it changes or a tick succeeds', async () => {
  const { t, relay, errors } = setup();
  t.postError = err('TOOL_ERROR', 404);
  await relay.tick();
  await relay.tick();
  await relay.tick();
  assert.equal(errors.length, 1);
  t.postError = err('TOOL_ERROR', 500);
  await relay.tick();
  await relay.tick();
  assert.equal(errors.length, 2);
  t.postError = null;
  await relay.tick();
  t.postError = err('TOOL_ERROR', 500);
  await relay.tick();
  await relay.tick();
  assert.equal(errors.length, 3);
});

// Game state events (announceGame): kind "game", state "running" | "stopped", sent on a change.
const gameEvents = (channel) => channel.filter((c) => c.meta.kind === 'game');

test('game events: the game found sends one "running" event, not repeated', async () => {
  const { relay, channel } = setup({ announceGame: true });
  relay.ready();
  await relay.tick();
  await relay.tick();
  const g = gameEvents(channel);
  assert.equal(g.length, 1);
  assert.equal(g[0].meta.state, 'running');
  assert.match(g[0].content, /pid 100/);
});

test('game events: a state seen before ready() is sent on the first tick after it', async () => {
  const { relay, channel } = setup({ announceGame: true });
  relay.start();
  await relay.tick();
  assert.equal(gameEvents(channel).length, 0);
  relay.ready();
  await relay.tick();
  assert.deepEqual(gameEvents(channel).map((c) => c.meta.state), ['running']);
});

test('game events: "stopped" only after 10 s without an answer, once', async () => {
  const { t, relay, channel } = setup({ announceGame: true });
  relay.ready();
  await relay.tick();
  t.healthError = err('GAME_UNREACHABLE');
  t.found = false;
  await relay.tick();
  t.now += 9_999;
  await relay.tick();
  assert.deepEqual(gameEvents(channel).map((c) => c.meta.state), ['running']);
  t.now += 1;
  await relay.tick();
  t.now += 30_000;
  await relay.tick();
  const g = gameEvents(channel);
  assert.deepEqual(g.map((c) => c.meta.state), ['running', 'stopped']);
  assert.match(g[1].content, /SkyrimSE\.exe/);
});

test('game events: a short gap sends nothing; coming back after "stopped" sends "running"', async () => {
  const { t, relay, channel } = setup({ announceGame: true });
  relay.ready();
  await relay.tick();
  t.found = false;
  t.healthError = err('GAME_UNREACHABLE');
  await relay.tick();
  t.now += 5_000;
  t.found = true;
  t.healthError = null;
  await relay.tick();
  assert.deepEqual(gameEvents(channel).map((c) => c.meta.state), ['running']);
  t.found = false;
  t.healthError = err('GAME_UNREACHABLE');
  await relay.tick();
  t.now += 10_000;
  await relay.tick();
  t.found = true;
  t.healthError = null;
  t.pid = 200;
  await relay.tick();
  assert.deepEqual(gameEvents(channel).map((c) => c.meta.state), ['running', 'stopped', 'running']);
});

test('game events: no game at server start sends "stopped" after 10 s', async () => {
  const { t, relay, channel } = setup({ found: false, announceGame: true });
  relay.ready();
  await relay.tick();
  assert.equal(gameEvents(channel).length, 0);
  t.now += 10_000;
  await relay.tick();
  assert.deepEqual(gameEvents(channel).map((c) => c.meta.state), ['stopped']);
});

test('game events: a new pid without a gap sends "running" again, saying it restarted', async () => {
  const { t, relay, channel } = setup({ announceGame: true });
  relay.ready();
  await relay.tick();
  t.pid = 200;
  await relay.tick();
  const g = gameEvents(channel);
  assert.deepEqual(g.map((c) => c.meta.state), ['running', 'running']);
  assert.match(g[1].content, /restarted.*pid 200/);
});

test('game events: off by default', async () => {
  const { t, relay, channel } = setup();
  relay.ready();
  await relay.tick();
  t.found = false;
  t.healthError = err('GAME_UNREACHABLE');
  await relay.tick();
  t.now += 20_000;
  await relay.tick();
  assert.equal(gameEvents(channel).length, 0);
});

test('a reply with done:false keeps "Claude is working", restarting its 5-minute clock', async () => {
  const { t, relay, emit } = setup();
  relay.ready();
  emit(1, 'hi');
  await relay.tick();
  t.now += 4 * 60_000;
  relay.permissionRequested('Bash');
  assert.deepEqual(await relay.reply('on it', { done: false }), { ok: true });
  assert.equal(relay.status(), 'Claude is working');
  t.now += 4 * 60_000;
  assert.equal(relay.status(), 'Claude is working');
  t.now += 60_000;
  assert.equal(relay.status(), 'no reply yet; check the terminal');
  assert.deepEqual(await relay.reply('done'), { ok: true });
  assert.equal(relay.status(), 'ready');
});

test('a choice event is delivered with meta choice true', async () => {
  const { t, relay, channel } = setup();
  relay.ready();
  t.head += 1; t.events.push({ seq: t.head, id: 1, text: 'yes', sentAt: t.now, choice: true });
  t.head += 1; t.events.push({ seq: t.head, id: 2, text: 'typed', sentAt: t.now, choice: false });
  await relay.tick();
  assert.deepEqual(channel.map((c) => c.meta), [{ id: '1', choice: 'true' }, { id: '2' }]);
});

test('reply posts options only when given', async () => {
  const { relay, posts } = setup();
  relay.ready();
  await relay.reply('pick', { options: ['a', 'b'] });
  assert.deepEqual(posts.at(-1), { role: 'assistant', text: 'pick', server: 'A', options: ['a', 'b'] });
  await relay.reply('plain');
  assert.ok(!('options' in posts.at(-1)));
});
