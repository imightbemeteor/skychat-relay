import { test } from 'node:test';
import assert from 'node:assert/strict';
import type { GameHandlers } from '../src/gamepipe.ts';
import type { GameState, JsonObject, StatusPost, ToGame, WatchEvent } from '../src/protocol.ts';
import { createRelay, type ReplyResult } from '../src/relay.ts';

// A fake game: openGame records what the relay sends; the test plays the game's side with say() and drop().
const errorOf = (r: ReplyResult) => (r.ok ? undefined : r.error);

interface FakeGameState {
  now: number;
  found: boolean;
  notTheGame: boolean;
  opens: number;
  sent: ToGame[];
  closed: number;
  onLine: (line: JsonObject) => void;
  onClose: () => void;
  autoHello: GameState | null; // what the game answers a hello with; null: nothing
  writable: boolean;
}

function setup({
  found = true,
  autoHello = 'allowed',
  notTheGame = false,
}: Partial<Pick<FakeGameState, 'found' | 'autoHello' | 'notTheGame'>> = {}) {
  const t: FakeGameState = {
    now: 1_000_000,
    found,
    notTheGame,
    opens: 0,
    sent: [],
    closed: 0,
    onLine: () => {},
    onClose: () => {},
    autoHello,
    writable: true,
  };
  const openGame = async ({ onLine = () => {}, onClose = () => {} }: GameHandlers) => {
    t.opens += 1;
    if (t.notTheGame) throw Object.assign(new Error('served by other.exe'), { code: 'NOT_THE_GAME' });
    if (!t.found) throw Object.assign(new Error('no game'), { code: 'GAME_NOT_FOUND' });
    t.onLine = onLine;
    t.onClose = onClose;
    return {
      send: (o: ToGame) => {
        if (!t.writable) return false;
        t.sent.push(o);
        if (o.type === 'hello' && t.autoHello) onLine({ type: 'hello', protocol: 1, state: t.autoHello, gamePid: 7 });
        return true;
      },
      close: () => {
        t.closed += 1;
      },
    };
  };
  const relay = createRelay({ now: () => t.now, openGame, name: 'sess' });
  const events: WatchEvent[] = [];
  const watch = () => relay.attachWatcher((e) => events.push(e));
  const once = () => {
    const got: WatchEvent[] = [];
    relay.attachWatcher((e) => got.push(e), { once: true });
    return got;
  };
  const say = (o: JsonObject) => t.onLine(o);
  const msg = (id: unknown, text: unknown = `m${String(id)}`, extra: JsonObject = {}) =>
    say({ type: 'message', id, text, sentAt: 0, ...extra });
  const posts = () => t.sent.filter((o) => o.type === 'post');
  const acks = () => posts().filter((p): p is StatusPost => p.role === 'status' && p.ackId !== undefined);
  const lastText = () => posts().at(-1)?.text;
  return { t, relay, events, watch, once, say, msg, posts, acks, lastText };
}

test('connect sends hello with the name and resolves with the game state', async () => {
  const { t, relay } = setup({ autoHello: 'waiting' });
  assert.deepEqual(await relay.connect(), { state: 'waiting' });
  assert.deepEqual(t.sent, [{ type: 'hello', protocol: 1, name: 'sess' }]);
  assert.deepEqual(await relay.connect(), { state: 'waiting' });
  assert.equal(t.opens, 1);
});

test('state events with no watcher: only the latest is kept', async () => {
  const { relay, events, watch, say } = setup({ autoHello: 'waiting' });
  await relay.connect();
  say({ type: 'hello', protocol: 1, state: 'allowed', gamePid: 7 });
  watch();
  assert.deepEqual(events, [{ event: 'allowed' }]);
});

test('waiting is emitted for a new connection, also when the game is found by tick', async () => {
  const { t, relay, events, watch } = setup({ found: false, autoHello: 'waiting' });
  await relay.connect();
  watch();
  t.found = true;
  t.now += 2_000;
  await relay.tick();
  assert.deepEqual(events, [{ event: 'waiting' }]);
});

test('disconnect during a pending connect settles it and a later connect works', async () => {
  const { t, relay } = setup({ autoHello: null });
  const first = relay.connect();
  await new Promise<unknown>((r) => setImmediate(r));
  relay.disconnect();
  assert.deepEqual(await first, { state: 'closed' });
  t.autoHello = 'allowed';
  assert.deepEqual(await relay.connect(), { state: 'allowed' });
  assert.equal(t.opens, 2);
});

test('connect resolves closed when the pipe breaks before the game says hello', async () => {
  const { t, relay } = setup({ autoHello: null });
  const p = relay.connect();
  await new Promise<unknown>((r) => setImmediate(r));
  t.onClose();
  assert.deepEqual(await p, { state: 'closed' });
});

test('a throwing watcher does not escape from the pipe handlers and connect still settles', async () => {
  const { t, relay } = setup({ autoHello: null });
  relay.attachWatcher(() => {
    throw new Error('boom');
  });
  const p = relay.connect();
  await new Promise<unknown>((r) => setImmediate(r));
  assert.doesNotThrow(() => t.onClose());
  assert.deepEqual(await p, { state: 'closed' });
});

test('allowed posts the status at once and every tick, waiting posts nothing', async () => {
  const { t, relay, posts, say } = setup({ autoHello: 'waiting' });
  await relay.connect();
  await relay.tick();
  assert.equal(posts().length, 0);
  say({ type: 'hello', protocol: 1, state: 'allowed', gamePid: 7 });
  assert.deepEqual(posts(), [{ type: 'post', role: 'status', text: 'ready' }]);
  await relay.tick();
  await relay.tick();
  assert.equal(posts().length, 3);
  assert.ok(posts().every((p) => p.text === 'ready' && !('ackId' in p)));
  assert.ok(t.sent.length >= 4);
});

test('a message is acked on receipt and starts working when handed over', async () => {
  const { relay, events, watch, msg, acks } = setup();
  await relay.connect();
  const detach = watch();
  msg(1, 'hi', { choice: true });
  assert.deepEqual(events.at(-1), { event: 'message', id: 1, text: 'hi', choice: true });
  assert.deepEqual(acks(), [{ type: 'post', role: 'status', text: 'Claude is working', ackId: 1 }]);
  assert.equal(relay.status(), 'Claude is working');
  detach();
});

test('messages wait for a watcher and arrive in order, acked meanwhile, not working yet', async () => {
  const { relay, events, watch, msg, acks } = setup();
  await relay.connect();
  msg(1);
  msg(2);
  msg(3);
  assert.deepEqual(
    acks().map((a) => a.ackId),
    [1, 2, 3],
  );
  assert.equal(relay.status(), 'ready');
  watch();
  assert.deepEqual(
    events.filter((e) => e.event === 'message').map((e) => e.id),
    [1, 2, 3],
  );
  assert.equal(relay.status(), 'Claude is working');
});

test('a restarted watcher gets nothing twice', async () => {
  const { relay, events, msg } = setup();
  await relay.connect();
  msg(1);
  const first: WatchEvent[] = [];
  const detach = relay.attachWatcher((e) => first.push(e));
  detach();
  msg(2);
  relay.attachWatcher((e) => events.push(e));
  assert.deepEqual(
    first.filter((e) => e.event === 'message').map((e) => e.id),
    [1],
  );
  assert.deepEqual(
    events.filter((e) => e.event === 'message').map((e) => e.id),
    [2],
  );
});

test('an id at or below the highest seen is skipped and not acked again', async () => {
  const { relay, events, watch, msg, acks } = setup();
  await relay.connect();
  watch();
  msg(5);
  msg(5);
  msg(3);
  msg(6);
  assert.deepEqual(
    events.filter((e) => e.event === 'message').map((e) => e.id),
    [5, 6],
  );
  assert.deepEqual(
    acks().map((a) => a.ackId),
    [5, 6],
  );
});

test('ids reset when the game connection is new', async () => {
  const { t, relay, events, watch, msg } = setup();
  await relay.connect();
  watch();
  msg(5);
  t.onClose();
  await relay.connect();
  msg(1, 'again');
  assert.deepEqual(
    events.filter((e) => e.event === 'message').map((e) => e.id),
    [5, 1],
  );
});

test('no watcher for 10 s reads session is not listening; attaching clears it', async () => {
  const { t, relay, watch, lastText } = setup();
  await relay.connect();
  t.now += 9_999;
  assert.equal(relay.status(), 'ready');
  t.now += 1;
  assert.equal(relay.status(), 'session is not listening');
  await relay.tick();
  assert.equal(lastText(), 'session is not listening');
  const detach = watch();
  assert.equal(relay.status(), 'ready');
  detach();
  t.now += 10_000;
  assert.equal(relay.status(), 'session is not listening');
});

test('held messages are not dropped for age', async () => {
  const { t, relay, events, watch, msg } = setup();
  await relay.connect();
  msg(1);
  t.now += 3_600_000;
  watch();
  assert.equal(events.filter((e) => e.event === 'message').length, 1);
});

test('working for 5 min reads no reply yet; check Claude Code', async () => {
  const { t, relay, watch, msg } = setup();
  await relay.connect();
  watch();
  msg(1);
  t.now += 5 * 60_000 - 1;
  assert.equal(relay.status(), 'Claude is working');
  t.now += 1;
  assert.equal(relay.status(), 'no reply yet; check Claude Code');
});

test('reply posts as assistant, ends working, and passes options only when given', async () => {
  const { relay, watch, msg, posts, lastText } = setup();
  await relay.connect();
  watch();
  msg(1);
  assert.deepEqual(relay.reply('pick', { options: ['a', 'b'] }), { ok: true });
  assert.deepEqual(posts().slice(-2), [
    { type: 'post', role: 'assistant', text: 'pick', options: ['a', 'b'] },
    { type: 'post', role: 'status', text: 'ready' }, // at once, so the working line goes with the reply
  ]);
  relay.reply('plain');
  assert.deepEqual(posts().at(-2), { type: 'post', role: 'assistant', text: 'plain' });
  relay.reply('on it', { done: false });
  assert.equal(lastText(), 'Claude is working');
});

test('reply done:false keeps working and restarts the clock', async () => {
  const { t, relay, watch, msg } = setup();
  await relay.connect();
  watch();
  msg(1);
  t.now += 4 * 60_000;
  assert.deepEqual(relay.reply('on it', { done: false }), { ok: true });
  t.now += 4 * 60_000;
  assert.equal(relay.status(), 'Claude is working');
  t.now += 60_000;
  assert.equal(relay.status(), 'no reply yet; check Claude Code');
  relay.reply('done');
  assert.equal(relay.status(), 'ready');
});

test('reply errors name the cause', async () => {
  const none = setup();
  assert.deepEqual(none.relay.reply('x'), { ok: false, error: 'not connected' });
  const waiting = setup({ autoHello: 'waiting' });
  await waiting.relay.connect();
  assert.deepEqual(waiting.relay.reply('x'), { ok: false, error: 'waiting for Allow in the game' });
  assert.equal(waiting.posts().length, 0);
  const refused = setup({ autoHello: 'refused' });
  await refused.relay.connect();
  assert.deepEqual(refused.relay.reply('x'), { ok: false, error: 'refused in the game' });
});

test('pipe break emits game-closed and reply says the game is not running', async () => {
  const { t, relay, events, watch } = setup();
  await relay.connect();
  watch();
  t.onClose();
  assert.deepEqual(events.at(-1), { event: 'game-closed' });
  assert.deepEqual(relay.reply('x'), { ok: false, error: 'the game is not running' });
  const before = t.sent.length;
  await relay.tick();
  assert.equal(t.sent.length, before);
});

test('replaced emits replaced, further replies fail, and a later pipe close adds nothing', async () => {
  const { t, relay, events, watch, say } = setup();
  await relay.connect();
  watch();
  say({ type: 'hello', protocol: 1, state: 'replaced', gamePid: 7 });
  t.onClose();
  assert.deepEqual(events.slice(-1), [{ event: 'replaced' }]);
  assert.deepEqual(relay.reply('x'), { ok: false, error: 'replaced by another session' });
});

test('disconnected by the player: held messages go, further replies fail, and a later connect works', async () => {
  const { t, relay, events, watch, say, msg } = setup();
  await relay.connect();
  msg(1); // no watcher: held
  say({ type: 'hello', protocol: 1, state: 'disconnected', gamePid: 7 });
  t.onClose();
  watch();
  assert.deepEqual(events, [{ event: 'disconnected' }]);
  assert.equal(t.closed, 1);
  assert.deepEqual(relay.reply('x'), { ok: false, error: 'disconnected by the player in the game' });
  const opens = t.opens;
  await relay.tick();
  assert.equal(t.opens, opens); // it does not come back by itself
  assert.deepEqual(await relay.connect(), { state: 'allowed' });
});

test('disconnected by the player during work: the watcher hears it, and a later connection starts fresh', async () => {
  const { t, relay, events, watch, say, msg } = setup();
  await relay.connect();
  watch();
  msg(1);
  assert.equal(relay.status(), 'Claude is working');
  events.length = 0;
  say({ type: 'hello', protocol: 1, state: 'disconnected', gamePid: 7 });
  t.onClose();
  assert.deepEqual(events, [{ event: 'disconnected' }]);
  assert.deepEqual(await relay.connect(), { state: 'allowed' });
  assert.equal(relay.status(), 'ready');
});

test('game not found retries once per tick for 60 s then emits game-not-found', async () => {
  const { t, relay, events, watch } = setup({ found: false });
  assert.deepEqual(await relay.connect(), { state: 'searching' });
  watch();
  for (let i = 0; i < 29; i++) {
    t.now += 2_000;
    await relay.tick();
  }
  assert.equal(t.opens, 30);
  assert.deepEqual(events, []);
  t.now += 2_000;
  await relay.tick();
  assert.deepEqual(events, [{ event: 'game-not-found' }]);
  const opens = t.opens;
  t.now += 2_000;
  await relay.tick();
  assert.equal(t.opens, opens);
});

test("a pipe that is not the game's ends the connect at once: one event, no retry, and a later connect tries again", async () => {
  const { t, relay, events, watch } = setup({ notTheGame: true });
  assert.deepEqual(await relay.connect(), { state: 'not-the-game' });
  watch();
  assert.deepEqual(events, [{ event: 'not-the-game', text: 'served by other.exe' }]);
  assert.deepEqual(relay.reply('x'), { ok: false, error: 'not connected' });
  for (let i = 0; i < 5; i++) {
    t.now += 2_000;
    await relay.tick();
  }
  assert.equal(t.opens, 1);
  assert.equal(events.length, 1);
  t.notTheGame = false;
  assert.deepEqual(await relay.connect(), { state: 'allowed' });
});

test('the retry ends silently when the game is found', async () => {
  const { t, relay, events, watch } = setup({ found: false });
  await relay.connect();
  watch();
  t.found = true;
  t.now += 2_000;
  await relay.tick();
  assert.deepEqual(events, [{ event: 'allowed' }]);
  t.now += 2_000;
  await relay.tick();
  assert.equal(t.opens, 2);
});

test('disconnect sends bye, closes and emits nothing', async () => {
  const { t, relay, events, watch } = setup();
  await relay.connect();
  watch();
  events.length = 0;
  relay.disconnect();
  assert.deepEqual(t.sent.at(-1), { type: 'bye' });
  assert.equal(t.closed, 1);
  assert.deepEqual(events, []);
  assert.equal(errorOf(relay.reply('x')), 'not connected');
});

test('unknown and malformed lines are ignored without throwing', async () => {
  const { relay, events, watch, say } = setup();
  await relay.connect();
  watch();
  events.length = 0;
  for (const line of [
    { type: 'wat' },
    null,
    5,
    'x',
    {},
    { type: 'message', id: 'a', text: 1 },
    { type: 'hello', state: 'bogus' },
  ])
    say(line as JsonObject); // lines.ts lets only objects through; the relay must survive anything
  assert.deepEqual(events, []);
  assert.equal(relay.status(), 'ready');
});

test('a write that throws on a live message keeps the event for the next watcher', async () => {
  const { relay, events, say, msg } = setup();
  await relay.connect();
  let broken = false;
  relay.attachWatcher((e) => {
    if (broken) throw new Error('gone');
    events.push(e);
  });
  broken = true;
  msg(1);
  broken = false;
  msg(2);
  relay.attachWatcher((e) => events.push(e));
  assert.deepEqual(
    events.filter((e) => e.event === 'message').map((e) => e.id),
    [1, 2],
  );
  void say;
});

test('a write that throws on refused still drops the pipe', async () => {
  const { t, relay, say } = setup();
  await relay.connect();
  relay.attachWatcher(() => {
    throw new Error('gone');
  });
  say({ type: 'hello', protocol: 1, state: 'refused', gamePid: 7 });
  assert.equal(t.closed, 1);
  const events: WatchEvent[] = [];
  relay.attachWatcher((e) => events.push(e));
  assert.deepEqual(events, [{ event: 'refused' }]);
});

test('a write that throws mid-flush puts the event back and the next watcher gets all once in order', async () => {
  const { relay, events, msg } = setup();
  await relay.connect();
  msg(1);
  msg(2);
  msg(3);
  let n = 0;
  assert.doesNotThrow(() =>
    relay.attachWatcher((e) => {
      if (++n === 2) throw new Error('gone');
      events.push(e);
    }),
  );
  relay.attachWatcher((e) => events.push(e));
  assert.deepEqual(
    events.filter((e) => e.event === 'message').map((e) => e.id),
    [1, 2, 3],
  );
});

test('no hello within 10 s of the pipe opening is a lost pipe', async () => {
  const { t, relay, events, watch } = setup({ autoHello: null });
  watch();
  const pending = relay.connect();
  await new Promise<unknown>((r) => setImmediate(r));
  t.now += 9_000;
  await relay.tick();
  t.now += 1_000;
  await relay.tick();
  assert.deepEqual(await pending, { state: 'closed' });
  assert.equal(t.closed, 1);
  assert.deepEqual(events, [{ event: 'game-closed' }]);
});

test('a once watcher gets one queued event and the rest stay queued for the next', async () => {
  const { relay, once, msg } = setup();
  await relay.connect();
  msg(1);
  msg(2);
  assert.deepEqual(once(), [{ event: 'allowed' }]);
  assert.deepEqual(once(), [{ event: 'message', id: 1, text: 'm1' }]);
  assert.deepEqual(once(), [{ event: 'message', id: 2, text: 'm2' }]);
  assert.deepEqual(once(), []);
});

test('a once watcher with nothing queued gets the next new event, then is detached', async () => {
  const { t, relay, events, watch, once, msg } = setup();
  await relay.connect();
  watch();
  events.length = 0;
  const got = once();
  assert.deepEqual(got, []);
  msg(1);
  msg(2);
  assert.deepEqual(got, [{ event: 'message', id: 1, text: 'm1' }]);
  assert.deepEqual(events, []);
  t.now += 10_000;
  assert.equal(relay.status(), 'session is not listening');
  assert.deepEqual(once(), [{ event: 'message', id: 2, text: 'm2' }]);
});

test('a once watcher whose write throws keeps the event for the next watcher', async () => {
  const { relay, once, msg } = setup();
  await relay.connect();
  once();
  msg(1);
  relay.attachWatcher(
    () => {
      throw new Error('gone');
    },
    { once: true },
  );
  assert.deepEqual(once(), [{ event: 'message', id: 1, text: 'm1' }]);
});

test('a reply longer than the window shows is refused, and nothing is sent', async () => {
  const { relay, posts } = setup();
  await relay.connect();
  assert.deepEqual(relay.reply('x'.repeat(8000)), { ok: true });
  const before = posts().length;
  const result = relay.reply('x'.repeat(8001));
  assert.match(errorOf(result) ?? '', /8001 bytes.*8000.*done.*false/);
  assert.equal(relay.reply('é'.repeat(4001)).ok, false); // bytes, not characters
  assert.equal(posts().length, before);
});

test('a new search does not hand its watcher the end of the last connection', async () => {
  const { t, relay, once } = setup();
  await relay.connect();
  t.onClose();
  t.found = false;
  assert.deepEqual(await relay.connect(), { state: 'searching' });
  assert.deepEqual(once(), []);
});

test('disconnect clears held messages but a later connect still gets its state event', async () => {
  const { relay, msg, once } = setup();
  await relay.connect();
  msg(1);
  msg(2);
  relay.disconnect();
  await relay.connect();
  assert.deepEqual(once(), [{ event: 'allowed' }]);
  assert.deepEqual(once(), []);
});

test('reply says the game is not running when the line could not be sent', async () => {
  const { t, relay, posts } = setup();
  await relay.connect();
  const before = posts().length;
  t.writable = false;
  assert.deepEqual(relay.reply('x'), { ok: false, error: 'the game is not running' });
  assert.equal(posts().length, before);
});

test('a name passed to a later connect is used for that hello', async () => {
  const { t, relay } = setup();
  await relay.connect();
  t.onClose();
  await relay.connect('second');
  await relay.connect();
  const hellos = t.sent.filter((o) => o.type === 'hello').map((o) => o.name);
  assert.deepEqual(hellos, ['sess', 'second']);
  t.onClose();
  await relay.connect();
  assert.equal(t.sent.filter((o) => o.type === 'hello').at(-1)?.name, 'second');
});

test('a connect right after a disconnect starts its own attempt, even while the first is still opening the pipe', async () => {
  const pending: (() => void)[] = [];
  const relay = createRelay({
    now: () => 0,
    name: 'sess',
    openGame: ({ onLine }) =>
      new Promise((resolve) => {
        pending.push(() =>
          resolve({
            send: (o: ToGame) => {
              if (o.type === 'hello') onLine?.({ type: 'hello', protocol: 1, state: 'waiting' });
              return true;
            },
            close: () => {},
          }),
        );
      }),
  });
  void relay.connect();
  relay.disconnect();
  const second = relay.connect();
  assert.equal(pending.length, 2);
  pending[0]?.(); // the abandoned attempt finishes first and must not disturb the second
  await new Promise<unknown>((r) => setImmediate(r));
  assert.equal(relay.connect(), second);
  pending[1]?.();
  assert.deepEqual(await second, { state: 'waiting' });
});

test('a game found by tick that never says hello is a lost pipe after 10 s', async () => {
  const { t, relay, events, watch } = setup({ found: false, autoHello: null });
  await relay.connect();
  watch();
  t.found = true;
  t.now += 2_000;
  const settled = await Promise.race([
    relay.tick().then(() => true),
    new Promise((r) => setTimeout(() => r(false), 200)),
  ]);
  assert.equal(settled, true, 'tick must not wait for the hello, or the next tick cannot time it out');
  t.now += 10_000;
  await relay.tick();
  assert.deepEqual(events, [{ event: 'game-closed' }]);
});

test('a hello that cannot be sent ends the connect as a lost pipe', async () => {
  const { t, relay, events, watch } = setup();
  watch();
  t.writable = false;
  assert.deepEqual(await relay.connect(), { state: 'closed' });
  assert.equal(t.closed, 1);
  assert.deepEqual(events, [{ event: 'game-closed' }]);
});

test('a pipe whose send throws makes reply fail instead of throwing', async () => {
  const relay = createRelay({
    now: () => 0,
    name: 'sess',
    openGame: async ({ onLine }) => ({
      send: (o: ToGame) => {
        if (o.type !== 'hello') throw new Error('broken');
        onLine?.({ type: 'hello', protocol: 1, state: 'allowed' });
        return true;
      },
      close: () => {},
    }),
  });
  assert.deepEqual(await relay.connect(), { state: 'allowed' });
  assert.deepEqual(relay.reply('hi'), { ok: false, error: 'the game is not running' });
});
