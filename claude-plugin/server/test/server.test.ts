import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Client } from '@modelcontextprotocol/sdk/client/index.js';
import { CallToolResultSchema } from '@modelcontextprotocol/sdk/types.js';
import { StdioClientTransport } from '@modelcontextprotocol/sdk/client/stdio.js';
import { spawn, spawnSync, type ChildProcess } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import net from 'node:net';
import { tmpdir } from 'node:os';
import { basename, join, resolve } from 'node:path';
import type { JsonObject } from '../src/protocol.ts';
import { startFakeGame, type FakeGame } from './fake-game-pipe.ts';
import { sleep, until } from './helpers.ts';

// Git's own bash first: started from PowerShell, `bash` on the PATH can be WSL's, which has neither
// this node nor C:/ paths.
function findBash() {
  const gitCore = spawnSync('git', ['--exec-path'], { encoding: 'utf8' }).stdout?.trim();
  const candidates = [...(gitCore ? [resolve(gitCore, '../../../bin/bash.exe')] : []), 'bash'];
  return candidates.find((bash) => spawnSync(bash, ['-c', 'node --version'], { stdio: 'ignore' }).status === 0);
}
const bash = findBash();
interface Watch {
  child: ChildProcess;
}
interface Context {
  client: Client;
  setTitle: (title: string) => void;
  game: FakeGame;
  watchers: Watch[];
}

async function withServer(fn: (context: Context) => Promise<void>, { confirm = true } = {}) {
  const game = await startFakeGame({ confirm });
  // Claude Code's settings folder. This process starts the server, so it stands in for Claude Code.
  const config = mkdtempSync(join(tmpdir(), 'claude-config-'));
  const setTitle = (title: string) => {
    mkdirSync(join(config, 'sessions'), { recursive: true });
    writeFileSync(join(config, 'sessions', `${process.pid}.json`), JSON.stringify({ name: title }));
  };
  const client = new Client({ name: 'test', version: '0' }, { capabilities: {} });
  const transport = new StdioClientTransport({
    command: process.execPath,
    args: ['src/index.ts'],
    env: { ...(process.env as Record<string, string>), SKYCHAT_PIPE: game.path, CLAUDE_CONFIG_DIR: config },
    stderr: 'ignore',
  });
  const watchers: Watch[] = [];
  try {
    await client.connect(transport);
    await fn({ client, game, watchers, setTitle });
  } finally {
    for (const w of watchers) w.child.kill();
    await client.close().catch(() => {});
    await game.close().catch(() => {});
    rmSync(config, { recursive: true, force: true });
  }
}

const call = async (client: Client, name: string, args: JsonObject = {}) => {
  const r = CallToolResultSchema.parse(await client.callTool({ name, arguments: args }));
  return { isError: r.isError === true, text: r.content.map((c) => (c.type === 'text' ? c.text : '')).join('\n') };
};
const commandOf = (text: string) => {
  const m = text.match(/^node "([^"\\]+)" (SkyChat\.watch\.[0-9a-f]{12}) ([0-9a-f]{32})$/m);
  assert.ok(m, `command in: ${text}`);
  assert.ok(!m[0].includes('\\'), `no backslash in: ${m[0]}`);
  const [line, file = '', pipe = '', token = ''] = m;
  return { file, pipe, path: '\\\\.\\pipe\\' + pipe, token, line };
};
function startWatch(cmd: ReturnType<typeof commandOf>, watchers: Watch[], extra: string[] = []) {
  const child = spawn(process.execPath, [cmd.file, ...extra, cmd.pipe, cmd.token], {
    stdio: ['ignore', 'pipe', 'ignore'],
  });
  const events: JsonObject[] = [];
  let buf = '';
  child.stdout.on('data', (d: Buffer) => {
    buf += String(d);
    let i;
    while ((i = buf.indexOf('\n')) >= 0) {
      events.push(JSON.parse(buf.slice(0, i)) as JsonObject);
      buf = buf.slice(i + 1);
    }
  });
  const exited = new Promise<number | null>((r) => child.on('close', (code) => r(code)));
  const w = { child, events, exited };
  watchers.push(w);
  return w;
}

test('with no tool call the server opens no pipe and lists exactly connect, reply, disconnect', () =>
  withServer(async ({ client, game }) => {
    const { tools } = await client.listTools();
    assert.deepEqual(tools.map((t) => t.name).sort(), ['connect', 'disconnect', 'reply']);
    const caps = client.getServerCapabilities();
    assert.equal(caps?.experimental, undefined);
    assert.equal(client.getServerVersion()?.name, 'link');
    await sleep(300);
    assert.equal(game.connections(), 0);
  }));

test('connect returns the state and the exact watch command', () =>
  withServer(async ({ client, game }) => {
    const r = await call(client, 'connect');
    assert.equal(r.isError, false);
    assert.match(r.text, /waiting/i);
    const cmd = commandOf(r.text);
    assert.ok(cmd.file.endsWith('watch.ts'));
    assert.match(cmd.file, /^([A-Za-z]:)?\/.*\/watch\.ts$/);
    assert.equal(game.pending()?.name.endsWith('(Claude Code)'), true);
    // again while connected: same command, still one game connection
    const again = commandOf((await call(client, 'connect')).text);
    assert.equal(again.line, cmd.line);
    assert.equal(game.connections(), 1);
  }));

test('the returned command line, run through Git Bash, attaches and receives an event', { skip: !bash }, () =>
  withServer(async ({ client, watchers }) => {
    const cmd = commandOf((await call(client, 'connect')).text);
    const child = spawn(bash ?? 'bash', ['-c', cmd.line.replace('watch.ts" ', 'watch.ts" --once ')], {
      stdio: ['ignore', 'pipe', 'ignore'],
    });
    watchers.push({ child });
    let out = '';
    child.stdout.on('data', (d: Buffer) => {
      out += String(d);
    });
    const code = await new Promise<unknown>((r) => child.on('close', r));
    assert.equal(code, 0);
    assert.deepEqual(JSON.parse(out.trim().split('\n')[0] ?? ''), { event: 'waiting' });
  }),
);

test('watch prints one JSON line per event and exits after game-closed; --once exits after one event', () =>
  withServer(async ({ client, game, watchers }) => {
    const cmd = commandOf((await call(client, 'connect')).text);
    const w = startWatch(cmd, watchers, ['--once']);
    assert.equal(await w.exited, 0);
    assert.deepEqual(w.events, [{ event: 'waiting' }]);
    const w2 = startWatch(cmd, watchers);
    await until(() => game.pending());
    game.allow();
    await until(() => w2.events.some((e) => e.event === 'allowed'));
    await game.close();
    assert.equal(await w2.exited, 0);
    assert.deepEqual(w2.events.at(-1), { event: 'game-closed' });
  }));

test('watch --once run again and again hands over every held event, one per run, none lost', () =>
  withServer(async ({ client, game, watchers }) => {
    const cmd = commandOf((await call(client, 'connect')).text);
    await until(() => game.pending());
    game.allow();
    await until(() => game.posts.length > 0);
    game.emit('one');
    game.emit('two');
    await until(() => game.posts.filter((p) => p.ackId !== undefined).length === 2);
    const got: JsonObject[] = [];
    for (let i = 0; i < 3; i++) {
      const w = startWatch(cmd, watchers, ['--once']);
      assert.equal(await w.exited, 0);
      assert.equal(w.events.length, 1);
      got.push(...w.events);
    }
    assert.deepEqual(got, [
      { event: 'allowed' },
      { event: 'message', id: 1, text: 'one' },
      { event: 'message', id: 2, text: 'two' },
    ]);
  }));

test('the connect text says how to run the command with Monitor', () =>
  withServer(async ({ client }) => {
    const r = await call(client, 'connect');
    assert.match(r.text, /Monitor tool at the longest timeout it allows/);
    assert.match(r.text, /start it again when it expires/);
    assert.doesNotMatch(r.text, /persistent/i);
  }));

test('connect says the name the game shows, also when a later connect asks for another one', () =>
  withServer(async ({ client, game }) => {
    assert.match((await call(client, 'connect', { name: 'alpha' })).text, /^Name in the game: alpha$/m);
    // still the same connection, so the game still shows the first name
    assert.match((await call(client, 'connect', { name: 'beta' })).text, /^Name in the game: alpha$/m);
    assert.equal(game.pending()?.name, 'alpha');
    await call(client, 'disconnect');
    await until(() => game.pending() === null);
    assert.match((await call(client, 'connect')).text, /^Name in the game: beta$/m);
    assert.equal(game.pending()?.name, 'beta');
  }));

test('the game shows the tab title, and a new title at the next connection', () =>
  withServer(async ({ client, game, setTitle }) => {
    const folder = basename(process.cwd());
    setTitle('First title');
    assert.ok((await call(client, 'connect')).text.includes(`\nName in the game: ${folder} "First title"\n`));
    assert.equal(game.pending()?.name, `${folder} "First title"`);
    await call(client, 'disconnect');
    await until(() => !game.pending());
    setTitle('Second title');
    await call(client, 'connect');
    assert.equal(game.pending()?.name, `${folder} "Second title"`);
  }));

test('a name given to connect wins over the tab title, also at a later connect without a name', () =>
  withServer(async ({ client, game, setTitle }) => {
    setTitle('Tab title');
    await call(client, 'connect', { name: 'alpha' });
    assert.equal(game.pending()?.name, 'alpha');
    await call(client, 'disconnect');
    await until(() => !game.pending());
    await call(client, 'connect');
    assert.equal(game.pending()?.name, 'alpha');
  }));

test('a name given to a later connect is shown in the game', () =>
  withServer(async ({ client, game }) => {
    await call(client, 'connect', { name: 'alpha' });
    await until(() => game.pending());
    assert.equal(game.pending()?.name, 'alpha');
    await call(client, 'disconnect');
    await until(() => game.pending() === null);
    await call(client, 'connect', { name: 'beta' });
    await until(() => game.pending());
    assert.equal(game.pending()?.name, 'beta');
  }));

test('a watcher without the right token receives nothing and is closed', () =>
  withServer(async ({ client }) => {
    const cmd = commandOf((await call(client, 'connect')).text);
    const s = net.connect(cmd.path);
    let got = '';
    s.on('data', (d: Buffer) => {
      got += String(d);
    });
    s.on('error', () => {});
    await new Promise<unknown>((r) => s.once('connect', r));
    s.write('{"token":"wrong"}\n');
    await new Promise<unknown>((r) => s.once('close', r));
    assert.equal(got, '');
  }));

test('end to end: message, reply, watcher restart loses and repeats nothing', () =>
  withServer(async ({ client, game, watchers }) => {
    const cmd = commandOf((await call(client, 'connect')).text);
    const w = startWatch(cmd, watchers);
    await until(() => w.events.some((e) => e.event === 'waiting'));
    game.allow();
    await until(() => w.events.some((e) => e.event === 'allowed'));
    game.emit('hello');
    await until(() => w.events.some((e) => e.event === 'message'));
    assert.deepEqual(w.events.at(-1), { event: 'message', id: 1, text: 'hello' });

    const r = await call(client, 'reply', { text: 'hi there', options: ['a', 'b'] });
    assert.equal(r.isError, false);
    await until(() => game.posts.some((p) => p.role === 'assistant' && p.text === 'hi there'));
    assert.deepEqual(game.posts.find((p) => p.text === 'hi there')?.options, ['a', 'b']);

    w.child.kill();
    await w.exited;
    game.emit('two');
    game.emit('three');
    await sleep(200);
    const w2 = startWatch(cmd, watchers);
    await until(() => w2.events.filter((e) => e.event === 'message').length >= 2);
    await sleep(200);
    assert.deepEqual(
      w2.events.filter((e) => e.event === 'message'),
      [
        { event: 'message', id: 2, text: 'two' },
        { event: 'message', id: 3, text: 'three' },
      ],
    );
  }));

test('a crash of the game reaches watch as game-closed, and reply then fails', () =>
  withServer(async ({ client, game, watchers }) => {
    const cmd = commandOf((await call(client, 'connect')).text);
    const w = startWatch(cmd, watchers);
    await until(() => w.events.some((e) => e.event === 'waiting'));
    game.allow();
    await until(() => w.events.some((e) => e.event === 'allowed'));
    game.crash();
    assert.equal(await w.exited, 0);
    assert.deepEqual(w.events.at(-1), { event: 'game-closed' });
    const r = await call(client, 'reply', { text: 'x' });
    assert.equal(r.isError, true);
    assert.match(r.text, /the game is not running/);
  }));

test('reply says why before connect and while waiting', () =>
  withServer(async ({ client }) => {
    assert.match((await call(client, 'reply', { text: 'x' })).text, /not connected/);
    await call(client, 'connect');
    const r = await call(client, 'reply', { text: 'x' });
    assert.equal(r.isError, true);
    assert.match(r.text, /waiting for Allow/);
  }));

test('disconnect sends bye and ends the watcher', () =>
  withServer(async ({ client, game, watchers }) => {
    const cmd = commandOf((await call(client, 'connect')).text);
    const w = startWatch(cmd, watchers);
    await until(() => w.events.some((e) => e.event === 'waiting'));
    game.allow();
    await until(() => w.events.some((e) => e.event === 'allowed'));
    assert.equal((await call(client, 'disconnect')).isError, false);
    assert.equal(await w.exited, 0);
    await until(() => game.connections() === 0);
  }));

test('/disconnect in the game reaches watch and ends it, reply then fails, and a later connect works', () =>
  withServer(async ({ client, game, watchers }) => {
    const connectAndAllow = async () => {
      const w = startWatch(commandOf((await call(client, 'connect')).text), watchers);
      await until(() => w.events.some((e) => e.event === 'waiting'));
      game.allow();
      await until(() => w.events.some((e) => e.event === 'allowed'));
      return w;
    };
    const w = await connectAndAllow();
    assert.equal(game.disconnect(), true);
    assert.equal(await w.exited, 0);
    assert.deepEqual(w.events.at(-1), { event: 'disconnected' });
    const r = await call(client, 'reply', { text: 'x' });
    assert.equal(r.isError, true);
    assert.match(r.text, /disconnected by the player in the game/);
    await until(() => game.connections() === 0);

    const again = await connectAndAllow();
    game.emit('back');
    await until(() => again.events.some((e) => e.event === 'message' && e.text === 'back'));
  }));

test('the server exits and leaves the game when its stdin closes after connect', async () => {
  const game = await startFakeGame({});
  const child = spawn(process.execPath, ['src/index.ts'], {
    env: { ...process.env, SKYCHAT_PIPE: game.path },
    stdio: ['pipe', 'pipe', 'ignore'],
  });
  const exited = new Promise<number | null>((r) => child.on('exit', r));
  let seen = '';
  child.stdout.on('data', (d: Buffer) => {
    seen += String(d);
  });
  const rpc = (o: object) => child.stdin.write(JSON.stringify({ jsonrpc: '2.0', ...o }) + '\n');
  try {
    rpc({
      id: 1,
      method: 'initialize',
      params: { protocolVersion: '2025-03-26', capabilities: {}, clientInfo: { name: 't', version: '0' } },
    });
    await until(() => seen.includes('"id":1'));
    rpc({ method: 'notifications/initialized' });
    rpc({ id: 2, method: 'tools/call', params: { name: 'connect', arguments: {} } });
    await until(() => seen.includes('"id":2'));
    assert.equal(game.connections(), 1);
    child.stdin.end();
    await Promise.race([
      exited,
      sleep(3000).then(() => {
        throw new Error('server still running');
      }),
    ]);
    await until(() => game.connections() === 0);
  } finally {
    child.kill();
    await game.close().catch(() => {});
  }
});

test('reply rejects blank options', () =>
  withServer(async ({ client }) => {
    const r = await call(client, 'reply', { text: 'x', options: ['ok', '  '] });
    assert.equal(r.isError, true);
    assert.match(r.text, /options/);
  }));

test('bad arguments and an unknown tool are errors, and the server keeps working', () =>
  withServer(async ({ client, game }) => {
    assert.deepEqual(await call(client, 'connect', { name: 5 }), { isError: true, text: 'name must be a string' });
    assert.deepEqual(await call(client, 'reply', { text: 5 }), { isError: true, text: 'reply needs a text string' });
    await assert.rejects(call(client, 'nope'), /unknown tool: nope/);
    assert.equal(game.connections(), 0);
    assert.match((await call(client, 'connect')).text, /State: waiting/);
  }));

test('a game started after connect is found by the retry, and its status keeps coming', async () => {
  const game = await startFakeGame({});
  const { path } = game;
  await game.close();
  const client = new Client({ name: 'test', version: '0' }, { capabilities: {} });
  await client.connect(
    new StdioClientTransport({
      command: process.execPath,
      args: ['src/index.ts'],
      env: { ...(process.env as Record<string, string>), SKYCHAT_PIPE: path },
      stderr: 'ignore',
    }),
  );
  let later: FakeGame | undefined;
  try {
    assert.match((await call(client, 'connect')).text, /State: searching/);
    later = await startFakeGame({ path });
    const found = later;
    await until(() => found.pending());
    found.allow();
    // The first status is sent on Allow; the next ones come from the timer.
    await until(() => found.posts.filter((p) => p.role === 'status').length >= 2);
  } finally {
    await client.close().catch(() => {});
    await later?.close().catch(() => {});
  }
});
