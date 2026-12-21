import { test } from 'node:test';
import assert from 'node:assert/strict';
import net from 'node:net';
import { connectGame } from '../src/gamepipe.js';
import { startFakeGame } from './fake-game-pipe.js';

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function until(fn, ms = 3000) {
  const end = Date.now() + ms;
  for (;;) {
    const v = fn();
    if (v) return v;
    if (Date.now() > end) throw new Error('timed out waiting');
    await sleep(10);
  }
}

test('hello reaches the game and waiting comes back', async () => {
  const game = await startFakeGame({});
  const lines = [];
  const client = await connectGame({ path: game.path, onLine: (o) => lines.push(o) });
  try {
    client.send({ type: 'hello', protocol: 1, name: 'claude' });
    await until(() => lines.length);
    assert.deepEqual(lines[0], { type: 'hello', protocol: 1, state: 'waiting', gamePid: 1000 });
    assert.deepEqual(game.pending(), { name: 'claude', replaces: '' });
  } finally {
    client.close();
    await game.close();
  }
});

test('allow then a post is recorded in posts', async () => {
  const game = await startFakeGame({});
  const lines = [];
  const client = await connectGame({ path: game.path, onLine: (o) => lines.push(o) });
  try {
    client.send({ type: 'hello', protocol: 1, name: 'claude' });
    await until(() => game.pending());
    game.allow();
    await until(() => lines.some((l) => l.state === 'allowed'));
    client.send({ type: 'post', role: 'assistant', text: 'hi', options: ['a', 'b'] });
    await until(() => game.posts.length);
    assert.deepEqual(game.posts[0], { type: 'post', role: 'assistant', text: 'hi', options: ['a', 'b'] });
    const id = game.emit('hello back', { choice: true });
    assert.equal(id, 1);
    await until(() => lines.some((l) => l.type === 'message'));
    const m = lines.find((l) => l.type === 'message');
    assert.equal(m.id, 1);
    assert.equal(m.text, 'hello back');
    assert.equal(m.choice, true);
    assert.equal(typeof m.sentAt, 'number');
  } finally {
    client.close();
    await game.close();
  }
});

test('no game gives GAME_NOT_FOUND', async () => {
  await assert.rejects(
    connectGame({ path: '\\\\.\\pipe\\ClaudeChat.test.nobody-home', onLine() {} }),
    (err) => err.code === 'GAME_NOT_FOUND',
  );
});

test('junk from a second client does not disturb the first', async () => {
  const game = await startFakeGame({});
  const lines = [];
  const client = await connectGame({ path: game.path, onLine: (o) => lines.push(o) });
  try {
    client.send({ type: 'hello', protocol: 1, name: 'claude' });
    await until(() => game.pending());
    game.allow();
    await until(() => lines.some((l) => l.state === 'allowed'));
    const raw = net.connect(game.path);
    await new Promise((r) => raw.once('connect', r));
    const rawClosed = new Promise((r) => raw.once('close', r));
    raw.write('garbage\n');
    await rawClosed;
    game.emit('still here');
    await until(() => lines.some((l) => l.type === 'message' && l.text === 'still here'));
  } finally {
    client.close();
    await game.close();
  }
});

test('stand-in gate: refuse, takeover with replaced, and closing', async () => {
  const game = await startFakeGame({});
  const a = [];
  const b = [];
  const ca = await connectGame({ path: game.path, onLine: (o) => a.push(o) });
  const cb = await connectGame({ path: game.path, onLine: (o) => b.push(o) });
  try {
    ca.send({ type: 'hello', protocol: 1, name: 'first' });
    await until(() => game.pending());
    game.refuse();
    await until(() => a.some((l) => l.state === 'refused'));
    const c1 = await connectGame({ path: game.path, onLine: (o) => a.push(o) });
    c1.send({ type: 'hello', protocol: 1, name: 'one' });
    await until(() => game.pending());
    game.allow();
    await until(() => a.some((l) => l.state === 'allowed'));
    cb.send({ type: 'hello', protocol: 1, name: 'two' });
    await until(() => game.pending());
    assert.deepEqual(game.pending(), { name: 'two', replaces: 'one' });
    game.allow();
    await until(() => a.some((l) => l.state === 'replaced'));
    await until(() => b.some((l) => l.state === 'allowed'));
    await game.close();
    await until(() => b.some((l) => l.type === 'closing'));
  } finally {
    ca.close();
    cb.close();
  }
});
