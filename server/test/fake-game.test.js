import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const script = fileURLToPath(new URL('../../scripts/fake-game.mjs', import.meta.url));

test('fake-game starts, takes a line on stdin and exits 0 when stdin closes', async () => {
  const child = spawn(process.execPath, [script], {
    env: { ...process.env, FAKE_GAME_PORT: '8926' },
    stdio: ['pipe', 'pipe', 'pipe'],
  });
  let stderr = '';
  child.stderr.on('data', (c) => (stderr += c));
  // Give it time to bind its port before sending the line and closing stdin.
  await new Promise((r) => setTimeout(r, 500));
  child.stdin.end('hello\n');
  const code = await new Promise((resolve) => child.on('exit', resolve));
  assert.equal(code, 0, stderr);
});
