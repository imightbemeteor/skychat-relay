// Checks that the game's pipe is served by Skyrim before this server says anything on it. Another
// program started by the same user could create the pipe first and pose as the game; its "game
// messages" would then reach the session as requests. The check is by the serving process's file
// name, so it stops a program that merely holds the name, not one that also names itself SkyrimSE.exe.
import { execFile } from 'node:child_process';
import { win32 } from 'node:path';
import { fileURLToPath } from 'node:url';

const SCRIPT = fileURLToPath(new URL('./owner.ps1', import.meta.url));
const GAME_EXES = new Set(['skyrimse.exe', 'skyrimvr.exe']);
const PROBE_MS = 20_000;
const ERROR_FILE_NOT_FOUND = 2;
const ERROR_PIPE_BUSY = 231;

const coded = (code, message) => Object.assign(new Error(message), { code });

// The full path, never the bare name: Windows looks for a bare name in the current folder first, and that is
// the user's project, so a powershell.exe in a cloned repo would run.
export function powershellPath(env = process.env) {
  return win32.join(env.SystemRoot || 'C:\\Windows', 'System32', 'WindowsPowerShell', 'v1.0', 'powershell.exe');
}

// Resolves what owner.ps1 printed: { pid, exe } or { error, code }. Never rejects.
export function probeOwner(pipe) {
  return new Promise((resolve) => {
    execFile(
      powershellPath(),
      ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', SCRIPT, '-Pipe', pipe],
      { timeout: PROBE_MS, windowsHide: true },
      (err, stdout) => {
        const line = String(stdout ?? '')
          .trim()
          .split(/\r?\n/)
          .pop();
        try {
          const parsed = JSON.parse(line);
          if (parsed !== null && typeof parsed === 'object') return resolve(parsed);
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
export function judgeOwner(result, path) {
  if (typeof result?.exe === 'string' && Number.isInteger(result.pid)) {
    const file = result.exe.split(/[\\/]/).pop();
    if (GAME_EXES.has(file.toLowerCase())) return;
    throw coded(
      'NOT_THE_GAME',
      `the pipe ${path} is served by ${file} (process ${result.pid}), not by Skyrim, so nothing was sent to it`,
    );
  }
  if (result?.error === 'open' && result.code === ERROR_FILE_NOT_FOUND)
    throw coded('GAME_NOT_FOUND', `no game on ${path}`);
  if (result?.error === 'open' && result.code === ERROR_PIPE_BUSY) throw new Error(`the pipe ${path} is busy`);
  const why =
    result?.error === 'open' || result?.error === 'server-pid'
      ? `Windows error ${result.code}`
      : String(result?.error ?? 'no answer');
  throw coded(
    'NOT_THE_GAME',
    `could not check which program serves the pipe ${path} (${why}), so nothing was sent to it`,
  );
}

// An openGame that checks the owner first. `probe` and `open` are injected for tests.
export function checkedOpen({ path, probe = probeOwner, open }) {
  return async (options) => {
    judgeOwner(await probe(path), path);
    return open({ ...options, path });
  };
}
