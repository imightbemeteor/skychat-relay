import { test } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { judgeOwner, checkedOpen, probeOwner, powershellPath } from '../src/owner.ts';
import type { GameConnection, GameHandlers } from '../src/gamepipe.ts';
import type { JsonObject } from '../src/protocol.ts';
import { startFakeGame } from './fake-game-pipe.ts';

const PIPE = '\\\\.\\pipe\\ClaudeChat.v1';
const thrown = (result: JsonObject | null): (Error & { code?: unknown }) | null => {
  try {
    judgeOwner(result, PIPE);
  } catch (e) {
    return e as Error;
  }
  return null;
};

test('a pipe served by Skyrim passes, whatever the folder or the case of the name', () => {
  assert.equal(thrown({ pid: 4, exe: 'D:\\Games\\Skyrim\\SkyrimSE.exe', sameUser: true }), null);
  assert.equal(thrown({ pid: 4, exe: 'D:/Games/Skyrim/skyrimse.EXE', sameUser: true }), null);
  assert.equal(thrown({ pid: 4, exe: 'C:\\VR\\SkyrimVR.exe', sameUser: true }), null);
});

test('a pipe served by another program is refused, and the message names it', () => {
  const e = thrown({ pid: 812, exe: 'C:\\Tools\\node.exe' });
  assert.equal(e?.code, 'NOT_THE_GAME');
  assert.match(e?.message ?? '', /served by node\.exe \(process 812\), not by Skyrim/);
  assert.equal(thrown({ pid: 9, exe: 'C:\\SkyrimSE.exe\\other.exe' })?.code, 'NOT_THE_GAME');
  assert.equal(thrown({ pid: 9, exe: 'C:\\x\\NotSkyrimSE.exe' })?.code, 'NOT_THE_GAME');
});

test('a SkyrimSE.exe of another Windows user is refused, also when its user is not known', () => {
  const e = thrown({ pid: 812, exe: 'C:\\g\\SkyrimSE.exe', sameUser: false });
  assert.equal(e?.code, 'NOT_THE_GAME');
  assert.match(e?.message ?? '', /SkyrimSE\.exe \(process 812\) of another Windows user/);
  assert.equal(thrown({ pid: 812, exe: 'C:\\g\\SkyrimSE.exe' })?.code, 'NOT_THE_GAME');
});

test('no pipe is game-not-found, a busy pipe is a plain error, and anything unknown is refused', () => {
  assert.equal(thrown({ error: 'open', code: 2 })?.code, 'GAME_NOT_FOUND');
  assert.equal(thrown({ error: 'open', code: 231 })?.code, undefined);
  assert.equal(thrown({ error: 'open', code: 5 })?.code, 'NOT_THE_GAME');
  assert.equal(thrown({ error: 'server-pid', code: 6 })?.code, 'NOT_THE_GAME');
  assert.equal(thrown({ error: 'the check did not run: spawn ENOENT', code: 0 })?.code, 'NOT_THE_GAME');
  assert.equal(thrown({ exe: 'C:\\SkyrimSE.exe' })?.code, 'NOT_THE_GAME'); // no process id
  assert.equal(thrown(null)?.code, 'NOT_THE_GAME');
});

test('checkedOpen opens the pipe only after the owner passes', async () => {
  let opened = 0;
  let asked: unknown;
  const connection: GameConnection = { send: () => true, close() {} };
  const open = (o: GameHandlers & { path: string }) => {
    opened += 1;
    asked = o;
    return Promise.resolve(connection);
  };
  const game = { pid: 1, exe: 'C:\\g\\SkyrimSE.exe', sameUser: true };
  const good = checkedOpen({ path: PIPE, probe: () => Promise.resolve(game), open });
  const onLine = () => {};
  assert.equal(await good({ onLine }), connection);
  assert.deepEqual(asked, { onLine, path: PIPE });
  const bad = checkedOpen({ path: PIPE, probe: () => Promise.resolve({ pid: 1, exe: 'C:\\g\\other.exe' }), open });
  await assert.rejects(bad({}), { code: 'NOT_THE_GAME' });
  assert.equal(opened, 1);
});

test('the real check names the program serving a pipe, and reports a missing pipe', async () => {
  const game = await startFakeGame();
  try {
    const owner = await probeOwner(game.path);
    assert.equal(owner.pid, process.pid);
    assert.equal(owner.sameUser, true);
    assert.equal(path.basename(String(owner.exe)).toLowerCase(), path.basename(process.execPath).toLowerCase());
    assert.equal(thrown(owner)?.code, 'NOT_THE_GAME');
  } finally {
    await game.close();
  }
  assert.deepEqual(await probeOwner('\\\\.\\pipe\\ClaudeChat.test.no-such-pipe'), { error: 'open', code: 2 });
});

test('PowerShell is run by its full path, so a powershell.exe in the project folder is never picked up', () => {
  assert.equal(powershellPath({ SystemRoot: 'D:\\Win' }), 'D:\\Win\\System32\\WindowsPowerShell\\v1.0\\powershell.exe');
  assert.ok(path.win32.isAbsolute(powershellPath({})));
});
