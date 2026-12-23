// The link server: an ordinary stdio MCP server. It does nothing, and touches no pipe, until `connect`.
// State and rules live in the relay; this file only wires them to MCP tools and the watcher pipe.
// stdout carries only the protocol; everything else goes to stderr.
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Server } from '@modelcontextprotocol/sdk/server/index.js';
import { StdioServerTransport } from '@modelcontextprotocol/sdk/server/stdio.js';
import { ListToolsRequestSchema, CallToolRequestSchema, type CallToolResult } from '@modelcontextprotocol/sdk/types.js';
import { createRelay, type ConnectState, type Relay } from './relay.ts';
import { connectGame, PIPE } from './gamepipe.ts';
import { checkedOpen } from './owner.ts';
import { startAttach, type Attach } from './attach.ts';
import { checkOptions } from './options.ts';
import { displayName, sessionFile, waitForTitle } from './session-name.ts';

const TICK_MS = 2000;
const TITLE_WAIT_MS = 5000;
// The watcher sits beside this file: .ts when run from the source, .js in the bundle.
const WATCH = fileURLToPath(new URL(import.meta.url.endsWith('.ts') ? './watch.ts' : './watch.js', import.meta.url));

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
        text: { type: 'string', description: 'The message to show, up to 8000 bytes' },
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

const STATE_TEXT: Partial<Record<ConnectState, string>> = {
  waiting: 'Waiting for the player to click Allow in the game.',
  allowed: 'Connected and allowed.',
  searching:
    'The game is not running. Still looking for it every 2 seconds, for up to 60 seconds; the watch command will report game-not-found if it never appears.',
  refused: 'The player refused the connection in the game.',
  replaced: 'Another session has replaced this one in the game.',
  disconnected: 'The player ended the connection in the game.',
  closed: 'The game closed the connection.',
  'not-the-game':
    "The game's pipe is not served by Skyrim, so this session did not connect. Tell the user; the watch command reports the details.",
};

// A pipe named by SKYCHAT_PIPE is a test or the fake game, which no Skyrim serves: only the real pipe is checked.
const openGame = process.env.SKYCHAT_PIPE ? connectGame : checkedOpen({ path: PIPE, open: connectGame });

const describe = (e: unknown) => (e instanceof Error ? (e.stack ?? e.message) : String(e));
const log = (line: string) => process.stderr.write(`link: ${line}\n`);
const text = (t: string, isError = false): CallToolResult => ({
  ...(isError ? { isError: true } : {}),
  content: [{ type: 'text', text: t }],
});

const mcp = new Server({ name: 'link', version: '0.5.0' }, { capabilities: { tools: {} } });

let relay: Relay | null = null;
let attach: Attach | null = null;
let attaching: Promise<Attach> | null = null;
let givenName: string | undefined; // the last name asked for with connect; it wins over the tab title

const nameToShow = async (): Promise<string> =>
  givenName ?? displayName(path.basename(process.cwd()), await waitForTitle(sessionFile(), TITLE_WAIT_MS));

function ensureRelay(name: string): Relay {
  if (relay) return relay;
  const made = createRelay({ now: Date.now, openGame, name });
  relay = made;
  let ticking = false;
  setInterval(() => {
    if (ticking) return;
    ticking = true;
    made
      .tick()
      .catch((e: unknown) => log(describe(e)))
      .finally(() => {
        ticking = false;
      });
  }, TICK_MS).unref();
  return made;
}

function ensureAttach(owner: Relay): Promise<Attach> {
  attaching ??= startAttach({ onAttach: (write, opts) => owner.attachWatcher(write, opts) }).then((a) => (attach = a));
  return attaching;
}

mcp.setRequestHandler(ListToolsRequestSchema, () => ({ tools: TOOLS }));

mcp.setRequestHandler(CallToolRequestSchema, async (req) => {
  const { name, arguments: args } = req.params;
  if (name === 'connect') {
    if (args?.name !== undefined && typeof args.name !== 'string') return text('name must be a string', true);
    givenName = args?.name || givenName;
    const shown = await nameToShow();
    const r = ensureRelay(shown);
    const a = await ensureAttach(r);
    const { state } = await r.connect(shown);
    // No backslash anywhere: Git Bash (which runs Monitor commands) eats them inside double quotes.
    const cmd = `node "${WATCH.replaceAll('\\', '/')}" ${a.name} ${a.token}`;
    return text(
      `${STATE_TEXT[state] ?? state}\nState: ${state}\nName in the game: ${r.gameName()}\nRun this with the Monitor tool at the longest timeout it allows, start it again when it expires, and act on each line it prints:\n${cmd}`,
    );
  }
  if (name === 'reply') {
    if (typeof args?.text !== 'string') return text('reply needs a text string', true);
    const bad = checkOptions(args.options);
    if (bad) return text(bad, true);
    if (!relay) return text('not connected', true);
    const result = relay.reply(args.text, { done: args.done !== false, options: args.options as string[] | undefined });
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

mcp.onerror = (e) => log(describe(e));
await mcp.connect(new StdioServerTransport());
