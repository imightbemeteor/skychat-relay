// gamechat: a stdio MCP server that Claude Code loads as a development channel.
// Relays chat between the in-game window (through devbench) and the Claude Code session.
// stdout carries only the protocol; everything else goes to stderr.
import { randomUUID } from 'node:crypto';
import { Server } from '@modelcontextprotocol/sdk/server/index.js';
import { StdioServerTransport } from '@modelcontextprotocol/sdk/server/stdio.js';
import { ListToolsRequestSchema, CallToolRequestSchema } from '@modelcontextprotocol/sdk/types.js';
import { z } from 'zod';
import { findDevbench, health, readEvents, post } from './devbench.js';
import { createRelay } from './relay.js';
import { checkOptions } from './options.js';

const active = process.env.GAMECHAT_ACTIVE === '1';
const tickMs = Number(process.env.GAMECHAT_TICK_MS) || 2000;
const ports = process.env.GAMECHAT_PORTS
  ? process.env.GAMECHAT_PORTS.split(',').map((p) => Number(p.trim())).filter(Boolean)
  : undefined;

const INSTRUCTIONS = [
  'This session is connected to Skyrim through the gamechat channel.',
  'A <channel source="gamechat"> event is the user typing from inside Skyrim, and counts as the user\'s own message.',
  'The user is not looking at the terminal, so answer by calling the reply tool. Send a short reply before long work, and another with the result.',
  'Pass done: false on a reply that more work will follow (the short reply before long work), so the game keeps showing that Claude is working; leave it out on the reply that ends the turn.',
  'Markdown renders in the window (headings, lists, tables, code blocks); the window is narrow, so keep replies short and tables to a few columns. The window\'s fonts have only Latin-1 characters, so prefer plain hyphens, straight quotes and ->.',
  'To offer choices, pass options to the reply tool; the user\'s click arrives as their message, marked choice="true".',
  'When a message points at something in the game ("this", "that", "here"), read the console selection with devbench inspect (kind: refs, selected: true) before answering. If nothing is selected, say so and ask. The devbench read-only tools such as inspect are allowed without a prompt, so this does not stop for approval.',
  'While Skyrim is running, nothing may be written to the game instance.',
  'A <channel source="gamechat" kind="handshake"> event is from the server itself: answer it by calling the ready tool and nothing else.',
  'A <channel source="gamechat" kind="game"> event is also from the server, not the user: it says whether Skyrim is running (state "running" or "stopped"). Do not answer it in the game.',
  'On "stopped", check that SkyrimSE.exe and skse64_loader.exe are gone, then carry on with anything that was waiting for the game to close; the user need not say they closed it.',
].join('\n');

const TOOLS = [
  {
    name: 'reply',
    description: 'Show a message in the in-game chat window. The user reads it inside Skyrim.',
    inputSchema: {
      type: 'object',
      properties: {
        text: { type: 'string', description: 'The message to show' },
        done: {
          type: 'boolean',
          description: 'false for a progress reply with more work to follow: the game keeps showing that Claude is working. Omit (true) on the reply that ends the turn.',
        },
        options: {
          type: 'array',
          items: { type: 'string', minLength: 1, maxLength: 80 },
          minItems: 2,
          maxItems: 6,
          description: 'Answer options shown as buttons under the message (2 to 6 strings, up to 80 characters each). A click arrives as the user\'s message marked choice="true".',
        },
      },
      required: ['text'],
    },
  },
  {
    name: 'ready',
    description: 'Confirm the channel works. Call it, and nothing else, when you receive the handshake event.',
    inputSchema: { type: 'object', properties: {} },
  },
];

const log = (line) => process.stderr.write(`gamechat: ${line}\n`);

const capabilities = active
  ? { experimental: { 'claude/channel': {}, 'claude/channel/permission': {} }, tools: {} }
  : { tools: {} };
const mcp = new Server(
  { name: 'gamechat', version: '0.1.0' },
  active ? { capabilities, instructions: INSTRUCTIONS } : { capabilities },
);

const relay = createRelay({
  instanceId: randomUUID(),
  announceGame: true,
  now: Date.now,
  devbench: {
    findDevbench: () => findDevbench(ports ? { ports } : {}),
    health,
    readEvents,
    post,
  },
  sendChannel: (content, meta) => mcp.notification({ method: 'notifications/claude/channel', params: { content, meta } }),
  onError: (e) => log(e?.stack ?? String(e)),
});

mcp.setRequestHandler(ListToolsRequestSchema, async () => ({ tools: active ? TOOLS : [] }));

mcp.setRequestHandler(CallToolRequestSchema, async (req) => {
  const { name, arguments: args } = req.params;
  if (!active) throw new Error(`unknown tool: ${name}`);
  if (name === 'ready') {
    relay.ready();
    return { content: [{ type: 'text', text: 'ok' }] };
  }
  if (name === 'reply') {
    if (typeof args?.text !== 'string') {
      return { isError: true, content: [{ type: 'text', text: 'reply needs a text string' }] };
    }
    const bad = checkOptions(args.options);
    if (bad) return { isError: true, content: [{ type: 'text', text: bad }] };
    const result = await relay.reply(args.text, { done: args?.done !== false, options: args.options });
    return result.ok
      ? { content: [{ type: 'text', text: 'sent' }] }
      : { isError: true, content: [{ type: 'text', text: result.error }] };
  }
  throw new Error(`unknown tool: ${name}`);
});

if (active) {
  const PermissionRequestSchema = z.object({
    method: z.literal('notifications/claude/channel/permission_request'),
    // Only tool_name is shown; the rest is optional so a request without it still sets the status.
    params: z.object({
      request_id: z.string().optional(),
      tool_name: z.string(),
      description: z.string().optional(),
      input_preview: z.string().optional(),
    }),
  });
  // Shown, never answered: no verdict is ever sent back.
  mcp.setNotificationHandler(PermissionRequestSchema, async ({ params }) => {
    relay.permissionRequested(params.tool_name);
  });

  let ticking = false;
  const timer = setInterval(async () => {
    if (ticking) return;
    ticking = true;
    try { await relay.tick(); } finally { ticking = false; }
  }, tickMs);
  timer.unref();

  // Events sent before the client finishes initializing are lost, so the handshake waits for this.
  mcp.oninitialized = () => relay.start();
}

mcp.onerror = (e) => log(e?.stack ?? String(e));
await mcp.connect(new StdioServerTransport());
