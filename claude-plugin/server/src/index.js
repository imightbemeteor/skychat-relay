// The link server: an ordinary stdio MCP server. It does nothing, and touches no pipe, until `connect`.
// State and rules live in the relay; this file only wires them to MCP tools and the watcher pipe.
// stdout carries only the protocol; everything else goes to stderr.
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Server } from '@modelcontextprotocol/sdk/server/index.js';
import { StdioServerTransport } from '@modelcontextprotocol/sdk/server/stdio.js';
import { ListToolsRequestSchema, CallToolRequestSchema } from '@modelcontextprotocol/sdk/types.js';
import { createRelay } from './relay.js';
import { connectGame, PIPE } from './gamepipe.js';
import { checkedOpen } from './owner.js';
import { startAttach } from './attach.js';
import { checkOptions } from './options.js';

const TICK_MS = 2000;
const WATCH_JS = fileURLToPath(new URL('./watch.js', import.meta.url));

const TOOLS = [
  {
    name: 'connect',
    description:
      "Connect this session to Skyrim's in-game chat window. Returns the command to run with the Monitor tool.",
    inputSchema: {
      type: 'object',
      properties: { name: { type: 'string', description: 'Name shown in the game for this session' } },
    },
  },
  {
    name: 'reply',
    description: 'Show a message in the in-game chat window. The user reads it inside Skyrim.',
    inputSchema: {
      type: 'object',
      properties: {
        text: { type: 'string', description: 'The message to show' },
        done: {
          type: 'boolean',
          description:
            'false for a progress reply with more work to follow: the game keeps showing that Claude is working. Omit (true) on the reply that ends the turn.',
        },
        options: {
          type: 'array',
          items: { type: 'string', minLength: 1, maxLength: 80 },
          minItems: 2,
          maxItems: 6,
          description:
            "Answer options shown as buttons under the message (2 to 6 non-blank strings, up to 80 characters each). A click arrives as the user's message marked choice.",
        },
      },
      required: ['text'],
    },
  },
  {
    name: 'disconnect',
    description: 'Leave the in-game chat window and close the connection.',
    inputSchema: { type: 'object', properties: {} },
  },
];

const STATE_TEXT = {
  waiting: 'Waiting for the player to click Allow in the game.',
  allowed: 'Connected and allowed.',
  searching:
    'The game is not running. Still looking for it every 2 seconds, for up to 60 seconds; the watch command will report game-not-found if it never appears.',
  refused: 'The player refused the connection in the game.',
  replaced: 'Another session has replaced this one in the game.',
  closed: 'The game closed the connection.',
  'not-the-game':
    "The game's pipe is not served by Skyrim, so this session did not connect. Tell the user; the watch command reports the details.",
};

// A pipe named by CLAUDECHAT_PIPE is a test or the fake game, which no Skyrim serves: only the real pipe is checked.
const openGame = process.env.CLAUDECHAT_PIPE ? connectGame : checkedOpen({ path: PIPE, open: connectGame });

const log = (line) => process.stderr.write(`link: ${line}\n`);
const text = (t, isError = false) => ({ ...(isError ? { isError: true } : {}), content: [{ type: 'text', text: t }] });

const mcp = new Server({ name: 'link', version: '0.1.0' }, { capabilities: { tools: {} } });

let relay = null;
let attach = null;
let attaching = null;

function ensureRelay(given) {
  if (relay) return relay;
  const name = given || `${path.basename(process.cwd())} (Claude Code)`;
  relay = createRelay({ now: Date.now, openGame, name });
  let ticking = false;
  setInterval(async () => {
    if (ticking) return;
    ticking = true;
    try {
      await relay.tick();
    } catch (e) {
      log(e?.stack ?? String(e));
    } finally {
      ticking = false;
    }
  }, TICK_MS).unref();
  return relay;
}

function ensureAttach() {
  attaching ??= startAttach({ onAttach: (write, opts) => relay.attachWatcher(write, opts) }).then((a) => (attach = a));
  return attaching;
}

mcp.setRequestHandler(ListToolsRequestSchema, async () => ({ tools: TOOLS }));

mcp.setRequestHandler(CallToolRequestSchema, async (req) => {
  const { name, arguments: args } = req.params;
  if (name === 'connect') {
    if (args?.name !== undefined && typeof args.name !== 'string') return text('name must be a string', true);
    const r = ensureRelay(args?.name);
    const a = await ensureAttach();
    const { state } = await r.connect(args?.name);
    // No backslash anywhere: Git Bash (which runs Monitor commands) eats them inside double quotes.
    const cmd = `node "${WATCH_JS.replaceAll('\\', '/')}" ${a.name} ${a.token}`;
    return text(
      `${STATE_TEXT[state] ?? state}\nState: ${state}\nRun this with the Monitor tool at the longest timeout it allows, start it again when it expires, and act on each line it prints:\n${cmd}`,
    );
  }
  if (name === 'reply') {
    if (typeof args?.text !== 'string') return text('reply needs a text string', true);
    const bad = checkOptions(args.options);
    if (bad) return text(bad, true);
    if (!relay) return text('not connected', true);
    const result = await relay.reply(args.text, { done: args?.done !== false, options: args.options });
    return result.ok ? text('sent') : text(result.error, true);
  }
  if (name === 'disconnect') {
    relay?.disconnect();
    attach?.dropWatcher();
    return text('disconnected');
  }
  throw new Error(`unknown tool: ${name}`);
});

// The session is gone when Claude Code closes our stdin: leave the game and exit.
function shutdown() {
  try {
    relay?.disconnect();
  } catch {
    /* exiting anyway */
  }
  attach?.close();
  process.exit(0);
}
process.stdin.on('end', shutdown);
process.stdin.on('close', shutdown);

mcp.onerror = (e) => log(e?.stack ?? String(e));
await mcp.connect(new StdioServerTransport());
