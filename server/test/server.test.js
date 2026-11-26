import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Client } from '@modelcontextprotocol/sdk/client/index.js';
import { StdioClientTransport } from '@modelcontextprotocol/sdk/client/stdio.js';
import { z } from 'zod';
import { startFakeDevbench } from './fake-devbench.js';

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
    for (const needle of ['<channel source="gamechat">', 'reply', 'plain text', 'instance', 'handshake', 'ready']) {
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

test('a permission_request becomes a status post and no verdict is sent', () =>
  withServer({ env: active }, async ({ client, fake, notes }) => {
    await client.callTool({ name: 'ready', arguments: {} });
    await client.notification({
      method: 'notifications/claude/channel/permission_request',
      params: { request_id: 'abcde', tool_name: 'Bash', description: 'run it', input_preview: 'ls' },
    });
    await until(() => fake.toolCalls.some((c) => c.role === 'status' && c.text === 'needs approval in the terminal: Bash'));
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
