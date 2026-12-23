import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { startAttach } from '../src/attach.ts';
import type { JsonObject, WatchEvent, WriteEvent } from '../src/protocol.ts';
import { sleep } from './helpers.ts';

const WATCH = fileURLToPath(new URL('../src/watch.ts', import.meta.url));

function run(args: string[]) {
  const child = spawn(process.execPath, [WATCH, ...args], { stdio: ['ignore', 'pipe', 'pipe'] });
  let out = '';
  let err = '';
  child.stdout.on('data', (d: Buffer) => {
    out += String(d);
  });
  child.stderr.on('data', (d: Buffer) => {
    err += String(d);
  });
  const done = new Promise<{ code: number | null; out: string; err: string }>((resolve) =>
    child.on('close', (code) => resolve({ code, out, err })),
  );
  return { child, done };
}
const lines = (out: string) =>
  out
    .split('\n')
    .filter(Boolean)
    .map((l) => JSON.parse(l) as JsonObject);

test('wrong token prints one error event and exits 1', async () => {
  const a = await startAttach({
    onAttach: () => {
      throw new Error('must not attach');
    },
  });
  try {
    const { code, out, err } = await run([a.path, 'nope']).done;
    assert.equal(code, 1);
    const events = lines(out);
    assert.equal(events.length, 1);
    assert.equal(events[0]?.event, 'error');
    assert.equal(err, '');
  } finally {
    a.close();
  }
});

test('missing attach pipe prints one error event and exits 1', async () => {
  const { code, out } = await run(['\\\\.\\pipe\\SkyChat.watch.absent', 'x']).done;
  assert.equal(code, 1);
  assert.deepEqual(
    lines(out).map((e) => e.event),
    ['error'],
  );
});

test('--once tells the server and exits 0 after the first event', async () => {
  let write: WriteEvent | undefined;
  let opts: { once: boolean } | undefined;
  const a = await startAttach({
    onAttach: (w, o) => {
      write = w;
      opts = o;
      return () => {};
    },
  });
  try {
    const w = run(['--once', a.path, a.token]);
    while (!write) await sleep(20);
    assert.deepEqual(opts, { once: true });
    write({ event: 'allowed' });
    const { code, out } = await w.done;
    assert.equal(code, 0);
    assert.deepEqual(lines(out), [{ event: 'allowed' }]);
  } finally {
    a.close();
  }
});

test('without --once the server is told it is not a once watcher', async () => {
  let opts: { once: boolean } | undefined;
  const a = await startAttach({
    onAttach: (_write, o) => {
      opts = o;
      return () => {};
    },
  });
  try {
    const w = run([a.path, a.token]);
    while (!opts) await sleep(20);
    assert.deepEqual(opts, { once: false });
    w.child.kill();
    await w.done;
  } finally {
    a.close();
  }
});

test('exits 0 after a terminal event', async () => {
  const terminal: WatchEvent[] = [
    { event: 'game-closed' },
    { event: 'refused' },
    { event: 'replaced' },
    { event: 'disconnected' },
    { event: 'game-not-found' },
    { event: 'not-the-game', text: 'x' },
  ];
  for (const event of terminal) {
    let write: WriteEvent | undefined;
    const a = await startAttach({
      onAttach: (w) => {
        write = w;
        return () => {};
      },
    });
    try {
      const w = run([a.path, a.token]);
      while (!write) await sleep(20);
      write(event);
      const { code, out } = await w.done;
      assert.equal(code, 0, event.event);
      assert.equal(lines(out)[0]?.event, event.event);
    } finally {
      a.close();
    }
  }
});

test('a new watcher replaces the old: old is detached first and exits 0 quietly', async () => {
  const log: string[] = [];
  const a = await startAttach({
    onAttach: () => {
      log.push('attach');
      return () => log.push('detach');
    },
  });
  try {
    const one = run([a.path, a.token]);
    while (log.length < 1) await sleep(20);
    const two = run(['--once', a.path, a.token]);
    const first = await one.done;
    assert.equal(first.code, 0);
    assert.equal(first.out, '');
    while (log.length < 3) await sleep(20);
    assert.deepEqual(log, ['attach', 'detach', 'attach']);
    two.child.kill();
    await two.done;
  } finally {
    a.close();
  }
});

test('a dead watcher makes write throw and detaches', async () => {
  let write: WriteEvent | undefined;
  let detached = false;
  const a = await startAttach({
    onAttach: (w) => {
      write = w;
      return () => {
        detached = true;
      };
    },
  });
  try {
    const w = run([a.path, a.token]);
    while (!write) await sleep(20);
    w.child.kill();
    await w.done;
    while (!detached) await sleep(20);
    const gone = write;
    assert.throws(() => gone({ event: 'allowed' }));
  } finally {
    a.close();
  }
});

test('a bare pipe name gets the pipe prefix and attaches', async () => {
  let write: WriteEvent | undefined;
  const a = await startAttach({
    onAttach: (w) => {
      write = w;
      return () => {};
    },
  });
  try {
    assert.match(a.name, /^SkyChat\.watch\.[0-9a-f]{12}$/);
    const w = run(['--once', a.name, a.token]);
    while (!write) await sleep(20);
    write({ event: 'allowed' });
    const { code, out } = await w.done;
    assert.equal(code, 0);
    assert.deepEqual(lines(out), [{ event: 'allowed' }]);
  } finally {
    a.close();
  }
});

test('without a pipe name and token it prints the usage as one error event and exits 1', async () => {
  for (const args of [[], ['--once'], ['SkyChat.watch.abc']]) {
    const { code, out } = await run(args).done;
    assert.equal(code, 1);
    const events = lines(out);
    assert.equal(events.length, 1);
    assert.equal(events[0]?.event, 'error');
    assert.match(String(events[0]?.text), /^usage: node watch\.ts/);
  }
});
