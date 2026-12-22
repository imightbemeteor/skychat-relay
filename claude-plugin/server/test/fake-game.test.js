// The interactive fake game, run as the real script, with a raw pipe client standing in for the link server.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import net from 'node:net';
import { spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { attachLines, sendLine } from '../src/lines.js';

const script = fileURLToPath(new URL('../../../scripts/fake-game.mjs', import.meta.url));
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const newPipe = () => `\\\\.\\pipe\\ClaudeChat.test.${randomBytes(6).toString('hex')}`;

async function until(fn, ms = 8000) {
  const end = Date.now() + ms;
  for (;;) {
    const v = fn();
    if (v) return v;
    if (Date.now() > end) throw new Error('timed out waiting');
    await sleep(25);
  }
}

function startScript(pipe, args = []) {
  const game = spawn(process.execPath, [script, ...args], {
    env: { ...process.env, CLAUDECHAT_PIPE: pipe },
    stdio: ['pipe', 'pipe', 'pipe'],
  });
  const state = { stdout: '', stderr: '' };
  game.stdout.on('data', (c) => (state.stdout += c));
  game.stderr.on('data', (c) => (state.stderr += c));
  state.exited = new Promise((resolve) => game.on('exit', resolve));
  state.printed = (line) => state.stdout.split(/\r?\n/).includes(line);
  state.game = game;
  return state;
}

async function connectClient(pipe, name) {
  const socket = await new Promise((resolve, reject) => {
    const s = net.connect(pipe);
    s.once('connect', () => resolve(s));
    s.once('error', reject);
  });
  const got = [];
  let closed = false;
  socket.on('close', () => {
    closed = true;
  });
  socket.on('error', () => {});
  attachLines(
    socket,
    (o) => got.push(o),
    () => {},
  );
  sendLine(socket, { type: 'hello', protocol: 1, name });
  return { socket, got, isClosed: () => closed };
}

async function gameWithSession(name = 'tester') {
  const pipe = newPipe();
  const s = startScript(pipe);
  await until(() => s.printed('[fake-game] listening') || s.stderr);
  const client = await connectClient(pipe, name);
  return { pipe, s, client };
}

test('typed line reaches a connected client after /allow', async () => {
  const { s, client } = await gameWithSession('my session');
  try {
    await until(() => s.printed('[request] my session'));
    await until(() => client.got.some((m) => m.type === 'hello' && m.state === 'waiting'));
    s.game.stdin.write('/allow\n');
    await until(() => client.got.some((m) => m.type === 'hello' && m.state === 'allowed'));

    s.game.stdin.write('hello there\n');
    const msg = await until(() => client.got.find((m) => m.type === 'message'));
    assert.equal(msg.text, 'hello there');
    assert.equal(msg.choice, undefined);

    // What the session posts is printed in the agreed formats.
    sendLine(client.socket, { type: 'post', role: 'status', text: 'ready' });
    sendLine(client.socket, { type: 'post', role: 'assistant', text: 'pick one', options: ['red', 'blue'], ackId: 1 });
    await until(() => s.printed('[status] ready'));
    await until(() => s.printed('[assistant] pick one'));
    await until(() => s.printed('[options] 1) red | 2) blue'));
    await until(() => s.printed('[ack] 1'));

    s.game.stdin.end();
    assert.equal(await s.exited, 0, s.stderr);
  } finally {
    client.socket.destroy();
    if (s.game.exitCode === null) s.game.kill();
  }
});

test('--no-confirm allows at once', async () => {
  const pipe = newPipe();
  const s = startScript(pipe, ['--no-confirm']);
  try {
    await until(() => s.printed('[fake-game] listening') || s.stderr);
    const client = await connectClient(pipe, 'quick');
    await until(() => client.got.some((m) => m.type === 'hello' && m.state === 'allowed'));
    client.socket.destroy();
  } finally {
    s.game.kill();
  }
});

test('/refuse closes the client', async () => {
  const { s, client } = await gameWithSession();
  try {
    await until(() => s.printed('[request] tester'));
    s.game.stdin.write('/refuse\n');
    await until(() => client.got.some((m) => m.type === 'hello' && m.state === 'refused'));
    await until(() => client.isClosed());
  } finally {
    client.socket.destroy();
    s.game.kill();
  }
});

test('/choose 2 sends the option as a choice', async () => {
  const { s, client } = await gameWithSession();
  try {
    await until(() => s.printed('[request] tester'));
    s.game.stdin.write('/allow\n');
    await until(() => client.got.some((m) => m.state === 'allowed'));
    sendLine(client.socket, { type: 'post', role: 'assistant', text: 'pick one', options: ['red', 'blue'] });
    await until(() => s.printed('[options] 1) red | 2) blue'));

    s.game.stdin.write('/choose 3\n');
    await until(() => s.printed('[fake-game] no option 3'));
    s.game.stdin.write('/choose 2\n');
    const msg = await until(() => client.got.find((m) => m.type === 'message'));
    assert.equal(msg.text, 'blue');
    assert.equal(msg.choice, true);
  } finally {
    client.socket.destroy();
    s.game.kill();
  }
});

test('refuses to start when the pipe name is taken', async () => {
  const pipe = newPipe();
  const first = startScript(pipe);
  try {
    await until(() => first.printed('[fake-game] listening') || first.stderr);
    const second = startScript(pipe);
    const code = await second.exited;
    assert.notEqual(code, 0);
    assert.equal(second.stderr.trim().split(/\r?\n/).length, 1, second.stderr);
    assert.match(second.stderr, /already/i);
  } finally {
    first.game.kill();
  }
});
