// The interactive fake game, run as the real script, with a raw pipe client standing in for the link server.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import net from 'node:net';
import { spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { fileURLToPath } from 'node:url';
import type { JsonObject } from '../src/protocol.ts';
import { attachLines, sendLine } from '../src/lines.ts';
import { until } from './helpers.ts';

const script = fileURLToPath(new URL('../../../scripts/fake-game.ts', import.meta.url));
const newPipe = () => `\\\\.\\pipe\\SkyChat.test.${randomBytes(6).toString('hex')}`;

function startScript(pipe: string, args: string[] = []) {
  const game = spawn(process.execPath, [script, ...args], {
    env: { ...process.env, SKYCHAT_PIPE: pipe },
    stdio: ['pipe', 'pipe', 'pipe'],
  });
  const output = { stdout: '', stderr: '' };
  game.stdout.on('data', (c: Buffer) => (output.stdout += String(c)));
  game.stderr.on('data', (c: Buffer) => (output.stderr += String(c)));
  return {
    game,
    output,
    exited: new Promise<number | null>((resolve) => game.on('exit', resolve)),
    printed: (line: string) => output.stdout.split(/\r?\n/).includes(line),
  };
}

async function connectClient(pipe: string, name: string) {
  const socket = await new Promise<net.Socket>((resolve, reject) => {
    const s = net.connect(pipe);
    s.once('connect', () => resolve(s));
    s.once('error', reject);
  });
  const got: JsonObject[] = [];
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
  await until(() => s.printed('[fake-game] listening') || s.output.stderr);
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
    assert.equal(await s.exited, 0, s.output.stderr);
  } finally {
    client.socket.destroy();
    if (s.game.exitCode === null) s.game.kill();
  }
});

test('--no-confirm allows at once', async () => {
  const pipe = newPipe();
  const s = startScript(pipe, ['--no-confirm']);
  try {
    await until(() => s.printed('[fake-game] listening') || s.output.stderr);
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

test('/disconnect ends the connection', async () => {
  const { s, client } = await gameWithSession();
  try {
    await until(() => s.printed('[request] tester'));
    s.game.stdin.write('/disconnect\n');
    await until(() => s.printed('[fake-game] no session is connected'));
    s.game.stdin.write('/allow\n');
    await until(() => client.got.some((m) => m.type === 'hello' && m.state === 'allowed'));
    s.game.stdin.write('/disconnect\n');
    await until(() => client.got.some((m) => m.type === 'hello' && m.state === 'disconnected'));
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
    await until(() => first.printed('[fake-game] listening') || first.output.stderr);
    const second = startScript(pipe);
    const code = await second.exited;
    assert.notEqual(code, 0);
    assert.equal(second.output.stderr.trim().split(/\r?\n/).length, 1, second.output.stderr);
    assert.match(second.output.stderr, /already/i);
  } finally {
    first.game.kill();
  }
});
