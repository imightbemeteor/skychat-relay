// Checks that the game's pipe is served by Skyrim before this server says anything on it. Another
// program started by the same user could create the pipe first and pose as the game; its "game
// messages" would then reach the session as requests. The check is by the serving process's Windows
// user and file name, so it does not stop a program of this user that also names itself SkyrimSE.exe.
import { execFile } from 'node:child_process';
import { win32 } from 'node:path';
import { fileURLToPath } from 'node:url';
import type { GameConnection, GameHandlers } from './gamepipe.ts';
import type { JsonObject } from './protocol.ts';

export type OpenGame = (handlers: GameHandlers) => Promise<GameConnection>;

// By way of the folder above, so that the path also holds from the bundle in dist/.
const SCRIPT = fileURLToPath(new URL('../src/owner.ps1', import.meta.url));
const GAME_EXES = new Set(['skyrimse.exe', 'skyrimvr.exe']);
const PROBE_MS = 20_000;
const ERROR_FILE_NOT_FOUND = 2;
const ERROR_PIPE_BUSY = 231;

const coded = (code: string, message: string) => Object.assign(new Error(message), { code });

// The full path, never the bare name: Windows looks for a bare name in the current folder first, and that is
// the user's project, so a powershell.exe in a cloned repo would run.
export function powershellPath(env: NodeJS.ProcessEnv = process.env): string {
  return win32.join(env.SystemRoot || 'C:\\Windows', 'System32', 'WindowsPowerShell', 'v1.0', 'powershell.exe');
}

// Resolves what owner.ps1 printed: { pid, exe, sameUser } or { error, code }. Never rejects.
export function probeOwner(pipe: string): Promise<JsonObject> {
  return new Promise((resolve) => {
    execFile(
      powershellPath(),
      ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', SCRIPT, '-Pipe', pipe],
      { timeout: PROBE_MS, windowsHide: true },
      (err, stdout) => {
        const line = stdout.trim().split(/\r?\n/).pop();
        try {
          const parsed: unknown = JSON.parse(line ?? '');
          if (parsed !== null && typeof parsed === 'object') return resolve(parsed as JsonObject);
        } catch {
          /* fall through */
        }
        resolve({ error: err ? `the check did not run: ${err.message}` : 'the check printed nothing', code: 0 });
      },
    );
  });
}

// Returns nothing when `result` names Skyrim. Otherwise throws: GAME_NOT_FOUND when there is no such
// pipe, a plain error when every pipe instance is busy (tried again later), and NOT_THE_GAME for
// everything else, because a pipe whose owner cannot be shown to be the game is not used.
export function judgeOwner(result: JsonObject | null, path: string): void {
  const { exe, pid, sameUser, error, code } = result ?? {};
  if (typeof exe === 'string' && typeof pid === 'number' && Number.isInteger(pid)) {
    const file = win32.basename(exe);
    const isGame = GAME_EXES.has(file.toLowerCase());
    if (isGame && sameUser === true) return;
    throw coded(
      'NOT_THE_GAME',
      `the pipe ${path} is served by ${file} (process ${pid})${isGame ? ' of another Windows user' : ''}, not by Skyrim, so nothing was sent to it`,
    );
  }
  if (error === 'open' && code === ERROR_FILE_NOT_FOUND) throw coded('GAME_NOT_FOUND', `no game on ${path}`);
  if (error === 'open' && code === ERROR_PIPE_BUSY) throw new Error(`the pipe ${path} is busy`);
  const reason = typeof error === 'string' ? error : 'no answer';
  const why = reason === 'open' || reason === 'server-pid' ? `Windows error ${String(code)}` : reason;
  throw coded(
    'NOT_THE_GAME',
    `could not check which program serves the pipe ${path} (${why}), so nothing was sent to it`,
  );
}

// An openGame that checks the owner first. `probe` and `open` are injected for tests.
export function checkedOpen({
  path,
  probe = probeOwner,
  open,
}: {
  path: string;
  probe?: (path: string) => Promise<JsonObject>;
  open: (options: GameHandlers & { path: string }) => Promise<GameConnection>;
}): OpenGame {
  return async (options) => {
    judgeOwner(await probe(path), path);
    return open({ ...options, path });
  };
}
