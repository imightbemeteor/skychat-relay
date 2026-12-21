// The smoke test without Claude: the real fake-game script, the real server, and an MCP client standing in for Claude.
import { test as realTest } from 'node:test';
// Skipped until Task 4 rewrites this suite for the pipe.
const test = (name, fn) => realTest(name, { skip: 'rewritten in Task 4' }, fn);
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { Client } from '@modelcontextprotocol/sdk/client/index.js';
import { StdioClientTransport } from '@modelcontextprotocol/sdk/client/stdio.js';

const PORT = 8926;
const script = fileURLToPath(new URL('../../scripts/fake-game.mjs', import.meta.url));
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function until(fn, ms = 8000) {
  const end = Date.now() + ms;
  for (;;) {
    const v = fn();
    if (v) return v;
    if (Date.now() > end) throw new Error('timed out waiting');
    await sleep(25);
  }
}

test('fake game and the real server talk end to end; /choose 2 emits option 2 as a choice', async () => {
  const game = spawn(process.execPath, [script], {
    env: { ...process.env, FAKE_GAME_PORT: String(PORT) },
    stdio: ['pipe', 'pipe', 'pipe'],
  });
  let stdout = '';
  let stderr = '';
  game.stdout.on('data', (c) => (stdout += c));
  game.stderr.on('data', (c) => (stderr += c));
  const exited = new Promise((resolve) => game.on('exit', resolve));
  const printed = (line) => stdout.split(/\r?\n/).includes(line);

  const client = new Client({ name: 'test', version: '0' }, { capabilities: {} });
  const notes = [];
  client.fallbackNotificationHandler = async (n) => { notes.push(n); };
  const transport = new StdioClientTransport({
    command: process.execPath,
    args: ['src/index.js'],
    env: { ...process.env, GAMECHAT_ACTIVE: '1', GAMECHAT_TICK_MS: '50', GAMECHAT_PORTS: String(PORT) },
    stderr: 'ignore',
  });
  try {
    // Wait until the fake game answers on its port.
    let up = false;
    const end = Date.now() + 8000;
    while (!up && Date.now() < end) {
      try { up = (await fetch(`http://127.0.0.1:${PORT}/api/health`)).ok; } catch { await sleep(50); }
    }
    assert.ok(up, `fake game did not start: ${stderr}`);

    await client.connect(transport);
    await until(() => printed('[session] connected'));
    await until(() => printed('[status] channel not confirmed'));

    await client.callTool({ name: 'ready', arguments: {} });
    await until(() => printed('[status] ready'));

    game.stdin.write('hello\n');
    await until(() => notes.find((n) => n.method === 'notifications/claude/channel' && n.params.content === 'hello'));
    await until(() => printed('[ack] 1'));
    await until(() => printed('[status] Claude is working'));

    await client.callTool({ name: 'reply', arguments: { text: 'hi there' } });
    await until(() => printed('[assistant] hi there'));

    await client.callTool({ name: 'reply', arguments: { text: 'pick one', options: ['red', 'blue'] } });
    await until(() => printed('[options] 1) red | 2) blue'));
    game.stdin.write('/choose 3\n');
    await until(() => printed('[fake-game] no option 3'));
    game.stdin.write('/choose 2\n');
    await until(() => notes.find((n) => n.params?.content === 'blue' && n.params.meta?.choice === 'true'));

    game.stdin.end();
    assert.equal(await exited, 0, stderr);
  } finally {
    await client.close().catch(() => {});
    if (game.exitCode === null) game.kill();
  }
});
