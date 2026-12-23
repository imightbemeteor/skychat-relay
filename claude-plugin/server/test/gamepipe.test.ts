import { test } from 'node:test';
import assert from 'node:assert/strict';
import net from 'node:net';
import { connectGame, openError } from '../src/gamepipe.ts';
import { codeOf, type JsonObject } from '../src/protocol.ts';
import { startFakeGame } from './fake-game-pipe.ts';
import { until } from './helpers.ts';

test('hello reaches the game and waiting comes back', async () => {
  const game = await startFakeGame({});
  const lines: JsonObject[] = [];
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
  const lines: JsonObject[] = [];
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
    assert.ok(m);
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
  await assert.rejects(connectGame({ path: '\\\\.\\pipe\\SkyChat.test.nobody-home', onLine() {} }), {
    code: 'GAME_NOT_FOUND',
  });
});

test('only ENOENT means the game is not found; other errors are kept as they are', () => {
  const missing = Object.assign(new Error('connect ENOENT x'), { code: 'ENOENT' });
  const notFound = openError(missing, 'x');
  assert.equal(codeOf(notFound), 'GAME_NOT_FOUND');
  assert.match(notFound.message, /ENOENT/);
  for (const code of ['EACCES', 'EPERM', 'EBUSY']) {
    const e = Object.assign(new Error(`connect ${code} x`), { code });
    assert.equal(openError(e, 'x'), e);
  }
});

test('junk from a second client does not disturb the first', async () => {
  const game = await startFakeGame({});
  const lines: JsonObject[] = [];
  const client = await connectGame({ path: game.path, onLine: (o) => lines.push(o) });
  try {
    client.send({ type: 'hello', protocol: 1, name: 'claude' });
    await until(() => game.pending());
    game.allow();
    await until(() => lines.some((l) => l.state === 'allowed'));
    const raw = net.connect(game.path);
    await new Promise<unknown>((r) => raw.once('connect', r));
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

test('stand-in gate: refuse, takeover with replaced, and the pipe closing', async () => {
  const game = await startFakeGame({});
  const a: JsonObject[] = [];
  const b: JsonObject[] = [];
  const ca = await connectGame({ path: game.path, onLine: (o) => a.push(o) });
  let closed = false;
  const cb = await connectGame({
    path: game.path,
    onLine: (o) => b.push(o),
    onClose: () => {
      closed = true;
    },
  });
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
    await until(() => closed);
  } finally {
    ca.close();
    cb.close();
  }
});

test('stand-in gate: the player ends the connection', async () => {
  const game = await startFakeGame({ confirm: false });
  const got: JsonObject[] = [];
  let closed = false;
  const client = await connectGame({
    path: game.path,
    onLine: (o) => got.push(o),
    onClose: () => {
      closed = true;
    },
  });
  try {
    assert.equal(game.disconnect(), false); // nobody is connected
    client.send({ type: 'hello', protocol: 1, name: 'one' });
    await until(() => got.some((l) => l.state === 'allowed'));
    assert.equal(game.disconnect(), true);
    await until(() => closed);
    assert.equal(got.at(-1)?.state, 'disconnected');
  } finally {
    client.close();
    await game.close();
  }
});

async function rawClient(path: string) {
  const socket = net.connect(path);
  await new Promise<unknown>((r) => socket.once('connect', r));
  socket.on('error', () => {});
  const closed = new Promise((r) => socket.once('close', r));
  return { socket, closed };
}

const badHellos: [string, JsonObject][] = [
  ['protocol 2', { type: 'hello', protocol: 2, name: 'x' }],
  ['no protocol', { type: 'hello', name: 'x' }],
  ['a name that is not a string', { type: 'hello', protocol: 1, name: 5 }],
  ['no name', { type: 'hello', protocol: 1 }],
];
for (const [label, hello] of badHellos) {
  test(`stand-in gate: a hello with ${label} closes the connection as a bad line`, async () => {
    const game = await startFakeGame({});
    try {
      const raw = await rawClient(game.path);
      raw.socket.write(JSON.stringify(hello) + '\n');
      await raw.closed;
      assert.equal(game.pending(), null);
    } finally {
      await game.close();
    }
  });
}

test('stand-in gate: a blank line closes the connection', async () => {
  const game = await startFakeGame({});
  try {
    const raw = await rawClient(game.path);
    raw.socket.write('\n');
    await raw.closed;
  } finally {
    await game.close();
  }
});

test('stand-in gate: a name is cut to 60 characters', async () => {
  const game = await startFakeGame({});
  const client = await connectGame({ path: game.path, onLine() {} });
  try {
    client.send({ type: 'hello', protocol: 1, name: 'n'.repeat(200) });
    await until(() => game.pending());
    assert.equal(game.pending()?.name, 'n'.repeat(60));
  } finally {
    client.close();
    await game.close();
  }
});

test('stand-in gate: the allowed session leaving turns a pending takeover into an ordinary request', async () => {
  const game = await startFakeGame({});
  const a: JsonObject[] = [];
  const ca = await connectGame({ path: game.path, onLine: (o) => a.push(o) });
  const cb = await connectGame({ path: game.path, onLine() {} });
  try {
    ca.send({ type: 'hello', protocol: 1, name: 'one' });
    await until(() => game.pending());
    game.allow();
    await until(() => a.some((l) => l.state === 'allowed'));
    cb.send({ type: 'hello', protocol: 1, name: 'two' });
    await until(() => game.pending());
    assert.deepEqual(game.pending(), { name: 'two', replaces: 'one' });
    ca.send({ type: 'bye' });
    await until(() => game.pending()?.replaces === '');
    assert.deepEqual(game.pending(), { name: 'two', replaces: '' });
  } finally {
    ca.close();
    cb.close();
    await game.close();
  }
});
