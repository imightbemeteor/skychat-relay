// What people install: the committed bundles, run as Claude Code runs them, with no npm packages.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Client } from '@modelcontextprotocol/sdk/client/index.js';
import { CallToolResultSchema } from '@modelcontextprotocol/sdk/types.js';
import { StdioClientTransport } from '@modelcontextprotocol/sdk/client/stdio.js';
import { spawn, type ChildProcess } from 'node:child_process';
import { cpSync, existsSync, mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import type { JsonObject } from '../src/protocol.ts';
import { startFakeGame } from './fake-game-pipe.ts';
import { bash, until } from './helpers.ts';

const plugin = fileURLToPath(new URL('../../', import.meta.url));
const bundlePath = fileURLToPath(new URL('../dist/index.js', import.meta.url));

// A copy of the plugin as an install has it, less what would let the source run: no packages, no .ts.
// The space in the folder's name is what a user's own profile folder can have.
function installCopy(): string {
  const copy = join(mkdtempSync(join(tmpdir(), 'sky chat ')), 'plugin');
  cpSync(plugin, copy, {
    recursive: true,
    filter: (from) => {
      const name = basename(from);
      if (name === 'node_modules') return false;
      if (basename(dirname(from)) === 'server' && name === 'test') return false;
      return !(basename(dirname(from)) === 'src' && name.endsWith('.ts'));
    },
  });
  return copy;
}

test(
  'an installed copy with no node_modules and a space in its path connects and watches',
  { skip: !bash },
  async () => {
    const copy = installCopy();
    const root = copy.replaceAll('\\', '/');
    const config = JSON.parse(readFileSync(join(copy, '.mcp.json'), 'utf8')) as {
      mcpServers: { link: { command: string; args: string[] } };
    };
    const { link } = config.mcpServers;
    const game = await startFakeGame({});
    const client = new Client({ name: 'test', version: '0' }, { capabilities: {} });
    let watcher: ChildProcess | undefined;
    try {
      await client.connect(
        new StdioClientTransport({
          command: link.command,
          // Claude Code fills this in itself; it is not a template string here.
          // eslint-disable-next-line no-template-curly-in-string
          args: link.args.map((arg) => arg.replaceAll('${CLAUDE_PLUGIN_ROOT}', root)),
          cwd: dirname(copy),
          env: { ...(process.env as Record<string, string>), SKYCHAT_PIPE: game.path },
          stderr: 'ignore',
        }),
      );
      const result = CallToolResultSchema.parse(
        await client.callTool({ name: 'connect', arguments: { name: 'Bundle' } }),
      );
      const text = result.content.map((c) => (c.type === 'text' ? c.text : '')).join('\n');
      assert.equal(game.pending()?.name, 'Bundle');
      const command = text.split('\n').at(-1) ?? '';
      assert.match(command, /^node "[^"\\]* [^"\\]*\/server\/dist\/watch\.js" /);

      watcher = spawn(bash ?? 'bash', ['-c', command], { stdio: ['ignore', 'pipe', 'ignore'] });
      const events: JsonObject[] = [];
      let out = '';
      watcher.stdout?.on('data', (d: Buffer) => {
        out += String(d);
        const lines = out.split('\n');
        out = lines.pop() ?? '';
        events.push(...lines.map((line) => JSON.parse(line) as JsonObject));
      });
      await until(() => events.some((e) => e.event === 'waiting'));
      game.allow();
      game.emit('hello');
      await until(() => events.some((e) => e.event === 'message' && e.text === 'hello'));
    } finally {
      watcher?.kill();
      await client.close().catch(() => {});
      await game.close().catch(() => {});
      rmSync(dirname(copy), { recursive: true, force: true, maxRetries: 10 });
    }
  },
);

test('the bundle finds owner.ps1', () => {
  const bundle = readFileSync(bundlePath, 'utf8');
  const [, relative = ''] = bundle.match(/new URL\(["']([^"']*owner\.ps1)["']/) ?? [];
  assert.ok(relative);
  assert.ok(existsSync(new URL(relative, pathToFileURL(bundlePath))));
});
