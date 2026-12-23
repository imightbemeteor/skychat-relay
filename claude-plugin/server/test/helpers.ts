// Shared by the tests.
import { spawnSync } from 'node:child_process';
import { resolve } from 'node:path';

// Git's own bash first: started from PowerShell, `bash` on the PATH can be WSL's, which has neither
// this node nor C:/ paths.
function findBash() {
  const gitCore = spawnSync('git', ['--exec-path'], { encoding: 'utf8' }).stdout?.trim();
  const candidates = [...(gitCore ? [resolve(gitCore, '../../../bin/bash.exe')] : []), 'bash'];
  return candidates.find((bash) => spawnSync(bash, ['-c', 'node --version'], { stdio: 'ignore' }).status === 0);
}
export const bash = findBash();

export const sleep = (ms: number): Promise<void> => new Promise((done) => setTimeout(done, ms));

// Calls fn until it returns something truthy, and resolves with that.
export async function until<T>(fn: () => T, ms = 8000): Promise<NonNullable<T>> {
  const end = Date.now() + ms;
  for (;;) {
    const value = fn();
    if (value) return value;
    if (Date.now() > end) throw new Error('timed out waiting');
    await sleep(20);
  }
}
