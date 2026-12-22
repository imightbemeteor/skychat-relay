import { test, type TestContext } from 'node:test';
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { displayName, readTitle, waitForTitle } from '../src/session-name.ts';
import { sleep } from './helpers.ts';

function tempFile(t: TestContext, content?: string): string {
  const dir = mkdtempSync(path.join(tmpdir(), 'session-name-'));
  t.after(() => rmSync(dir, { recursive: true, force: true }));
  const file = path.join(dir, '1.json');
  if (content !== undefined) writeFileSync(file, content);
  return file;
}

test('the name is the folder and the quoted tab title', () => {
  assert.equal(displayName('my-mod', 'Skyrim chat connection'), 'my-mod "Skyrim chat connection"');
});

test('without a title the name says Claude Code', () => {
  assert.equal(displayName('my-mod', null), 'my-mod (Claude Code)');
});

test('a long title is shortened so that the closing quote survives the 60 byte limit of the game', () => {
  const name = displayName('my-mod', 'a'.repeat(100));
  assert.equal(name, `my-mod "${'a'.repeat(48)}..."`);
  assert.equal(Buffer.byteLength(name), 60);
});

test('a long title is measured in bytes and never cut inside a character', () => {
  const name = displayName('my-mod', 'é'.repeat(100));
  assert.equal(name, `my-mod "${'é'.repeat(24)}..."`);
});

test('a long folder leaves room for the title', () => {
  const name = displayName('f'.repeat(80), 'Skyrim chat connection');
  assert.equal(name, `${'f'.repeat(21)}... "Skyrim chat connection"`);
});

test('the title is read from the session file, with its whitespace collapsed', (t) => {
  assert.equal(readTitle(tempFile(t, JSON.stringify({ name: ' Two\n lines ' }))), 'Two lines');
});

test('a missing, broken or nameless session file has no title', (t) => {
  assert.equal(readTitle(tempFile(t)), null);
  for (const content of ['{"na', 'null', '{}', '{"name":5}', '{"name":"  "}']) {
    assert.equal(readTitle(tempFile(t, content)), null, content);
  }
});

test('a title written a moment later is waited for', async (t) => {
  const file = tempFile(t, '{}');
  const waiting = waitForTitle(file, 5000);
  await sleep(50);
  writeFileSync(file, JSON.stringify({ name: 'Late title' }));
  assert.equal(await waiting, 'Late title');
});

test('the wait for a title ends at its limit', async (t) => {
  assert.equal(await waitForTitle(tempFile(t, '{}'), 300), null);
});

test('without a session file there is no wait', async (t) => {
  const start = Date.now();
  assert.equal(await waitForTitle(tempFile(t), 5000), null);
  assert.ok(Date.now() - start < 1000);
});
