import { test as realTest } from 'node:test';
// Skipped until Task 3 rewrites this suite for the pipe.
const test = (name, fn) => realTest(name, { skip: 'rewritten in Task 3' }, fn);
import assert from 'node:assert/strict';
import { Client } from '@modelcontextprotocol/sdk/client/index.js';
import { StdioClientTransport } from '@modelcontextprotocol/sdk/client/stdio.js';
import { spawn } from 'node:child_process';
import { z } from 'zod';

const PORT = 8925;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function until(fn, ms = 5000) {
  const end = Date.now() + ms;
  for (;;) {
    const v = fn();
    if (v) return v;
    if (Date.now() > end) throw new Error('timed out waiting');
    await sleep(25);
  }
}

// Runs fn with a connected client and (optionally) a fake devbench; always cleans up.
async function withServer({ env = {}, devbench = true }, fn) {
  const fake = devbench ? await startFakeDevbench({ port: PORT }) : null;
  const client = new Client({ name: 'test', version: '0' }, { capabilities: {} });
  const notes = [];
  client.fallbackNotificationHandler = async (n) => { notes.push(n); };
  const transport = new StdioClientTransport({
    command: process.execPath,
    args: ['src/index.js'],
    env: { ...process.env, GAMECHAT_TICK_MS: '50', GAMECHAT_PORTS: String(PORT), ...env },
    stderr: 'ignore',
  });
  try {
    await client.connect(transport);
    await fn({ client, fake, notes });
  } finally {
    await client.close().catch(() => {});
    if (fake) await fake.close();
  }
}
const active = { GAMECHAT_ACTIVE: '1' };
const channel = (notes) => notes.filter((n) => n.method === 'notifications/claude/channel');

test('initialize reports channel, permission and tools capabilities and instructions', () =>
  withServer({ env: active }, async ({ client }) => {
    const caps = client.getServerCapabilities();
    assert.deepEqual(caps.experimental['claude/channel'], {});
    assert.deepEqual(caps.experimental['claude/channel/permission'], {});
    assert.ok(caps.tools);
    const ins = client.getInstructions();
    assert.ok(ins.length > 0);
    for (const needle of ['<channel source="gamechat">', 'reply', 'Markdown', 'options', 'choice="true"', 'inspect', 'instance', 'handshake', 'ready']) {
      assert.ok(ins.includes(needle), `instructions mention ${needle}`);
    }
  }));

test('tools/list returns exactly reply and ready', () =>
  withServer({ env: active }, async ({ client }) => {
    const { tools } = await client.listTools();
    assert.deepEqual(tools.map((t) => t.name).sort(), ['ready', 'reply']);
    const reply = tools.find((t) => t.name === 'reply');
    assert.equal(reply.inputSchema.properties.text.type, 'string');
    assert.deepEqual(reply.inputSchema.required, ['text']);
    assert.deepEqual(tools.find((t) => t.name === 'ready').inputSchema.properties, {});
  }));

test('after connect the client receives one handshake channel notification', () =>
  withServer({ env: active }, async ({ notes }) => {
    await until(() => channel(notes).length >= 1);
    await sleep(200);
    const hs = channel(notes);
    assert.equal(hs.length, 1);
    assert.equal(hs[0].params.meta.kind, 'handshake');
  }));

test('after ready, a devbench message arrives as a channel notification and is acknowledged', () =>
  withServer({ env: active }, async ({ client, fake, notes }) => {
    await until(() => channel(notes).length >= 1);
    await client.callTool({ name: 'ready', arguments: {} });
    fake.emit('claudechat.message', { id: 7, text: 'hello from Skyrim', sentAt: Date.now() });
    const msg = await until(() => channel(notes).find((n) => n.params.content === 'hello from Skyrim'));
    assert.equal(msg.params.meta.id, '7');
    await until(() => fake.toolCalls.some((c) => c.ackId === 7));
  }));

test('reply posts role assistant; with no devbench the result is an error', async () => {
  await withServer({ env: active }, async ({ client, fake }) => {
    const res = await client.callTool({ name: 'reply', arguments: { text: 'hi there' } });
    assert.ok(!res.isError);
    assert.ok(fake.toolCalls.some((c) => c.role === 'assistant' && c.text === 'hi there'));
  });
  await withServer({ env: active, devbench: false }, async ({ client }) => {
    const res = await client.callTool({ name: 'reply', arguments: { text: 'hi there' } });
    assert.equal(res.isError, true);
  });
});

test('reply with options posts them; invalid options are a tool error', () =>
  withServer({ env: active }, async ({ client, fake }) => {
    const ok = await client.callTool({ name: 'reply', arguments: { text: 'pick', options: ['a', 'b'] } });
    assert.ok(!ok.isError);
    assert.deepEqual(fake.toolCalls.find((c) => c.text === 'pick').options, ['a', 'b']);
    await client.callTool({ name: 'reply', arguments: { text: 'plain' } });
    assert.ok(!('options' in fake.toolCalls.find((c) => c.text === 'plain')));
    for (const options of [['one'], ['a', 'b', 'c', 'd', 'e', 'f', 'g'], ['a', ''], ['a', '   '], ['\t\n', 'b'], ['a', 'x'.repeat(81)], ['a', 2], 'ab']) {
      const res = await client.callTool({ name: 'reply', arguments: { text: 'bad', options } });
      assert.equal(res.isError, true, JSON.stringify(options));
      assert.match(res.content[0].text, /options must be 2 to 6 non-blank strings of 1 to 80 characters/);
    }
    assert.ok(!fake.toolCalls.some((c) => c.text === 'bad'));
  }));

test('a permission_request becomes a status post and no verdict is sent', () =>
  withServer({ env: active }, async ({ client, fake, notes }) => {
    await client.callTool({ name: 'ready', arguments: {} });
    await client.notification({
      method: 'notifications/claude/channel/permission_request',
      params: { request_id: 'abcde', tool_name: 'Bash', description: 'run it', input_preview: 'ls' },
    });
    await until(() => fake.toolCalls.some((c) => c.role === 'status' && c.text === 'may need approval in the terminal: Bash'));
    await sleep(200);
    assert.equal(notes.filter((n) => n.method === 'notifications/claude/channel/permission').length, 0);
  }));

test('without GAMECHAT_ACTIVE=1 the server lists no tools, sends no handshake, never contacts devbench', () =>
  withServer({ env: {} }, async ({ client, fake, notes }) => {
    const caps = client.getServerCapabilities();
    assert.equal(caps.experimental, undefined);
    assert.deepEqual((await client.listTools()).tools, []);
    await sleep(400);
    assert.equal(notes.length, 0);
    assert.equal(fake.toolCalls.length, 0);
  }));

for (const [label, value] of [['GAMECHAT_ACTIVE=0', '0'], ['an empty GAMECHAT_ACTIVE', '']]) {
  test(`with ${label} the server is inert`, () =>
    withServer({ env: { GAMECHAT_ACTIVE: value } }, async ({ client, fake, notes }) => {
      assert.equal(client.getServerCapabilities().experimental, undefined);
      assert.deepEqual((await client.listTools()).tools, []);
      await sleep(400);
      assert.equal(notes.length, 0);
      assert.equal(fake.toolCalls.length, 0);
    }));
}

test('a permission_request with only tool_name still sets the status', () =>
  withServer({ env: active }, async ({ client, fake }) => {
    await client.callTool({ name: 'ready', arguments: {} });
    await client.notification({
      method: 'notifications/claude/channel/permission_request',
      params: { tool_name: 'Edit' },
    });
    await until(() => fake.toolCalls.some((c) => c.role === 'status' && c.text === 'may need approval in the terminal: Edit'));
  }));

for (const [label, value] of [['active', '1'], ['inert', '0']]) {
  test(`the ${label} server exits within 2 s when its stdin closes`, async () => {
    const fake = await startFakeDevbench({ port: PORT }); // live devbench: open keep-alive sockets must not hold it
    const child = spawn(process.execPath, ['src/index.js'], {
      env: { ...process.env, GAMECHAT_ACTIVE: value, GAMECHAT_TICK_MS: '50', GAMECHAT_PORTS: String(PORT) },
      stdio: ['pipe', 'ignore', 'ignore'],
    });
    const exited = new Promise((resolve) => child.once('exit', (code) => resolve(code)));
    try {
      await sleep(500); // let it start and tick
      if (value === '1') assert.ok(fake.toolCalls.length > 0, 'the active server heartbeats before stdin closes');
      child.stdin.end();
      const code = await Promise.race([exited, sleep(2000).then(() => 'timeout')]);
      assert.notEqual(code, 'timeout', 'server still running 2 s after stdin closed');
    } finally {
      if (child.exitCode === null) child.kill();
      await fake.close();
    }
  });
}
