import { test } from 'node:test';
import assert from 'node:assert/strict';
import { PassThrough } from 'node:stream';
import type { JsonObject } from '../src/protocol.ts';
import { attachLines, sendLine, MAX_LINE } from '../src/lines.ts';

function pair() {
  const socket = new PassThrough();
  const got: JsonObject[] = [];
  const bad: string[] = [];
  attachLines(
    socket,
    (o) => got.push(o),
    (r) => bad.push(r),
  );
  return { socket, got, bad };
}

test('splits lines across chunk boundaries', () => {
  const { socket, got, bad } = pair();
  socket.write('{"a":1}\n{"b"');
  socket.write(':2}\n');
  socket.end();
  return new Promise((resolve) => socket.on('close', resolve)).then(() => {
    assert.deepEqual(got, [{ a: 1 }, { b: 2 }]);
    assert.deepEqual(bad, []);
  });
});

test('one line carries awkward text', async () => {
  const text = 'line1\nline2 "quoted" \\ back ÿ → arrow ' + 'x'.repeat(9000);
  const a = new PassThrough();
  const chunks: Buffer[] = [];
  a.on('data', (c: Buffer) => chunks.push(c));
  assert.equal(sendLine(a, { type: 'post', text }), true);
  const wire = Buffer.concat(chunks).toString('utf8');
  assert.equal(wire.indexOf('\n'), wire.length - 1, 'exactly one newline, at the end');
  assert.deepEqual(JSON.parse(wire), { type: 'post', text });
  const { socket, got } = pair();
  socket.write(wire);
  await new Promise<unknown>((r) => setImmediate(r));
  assert.deepEqual(got, [{ type: 'post', text }]);
});

test('sendLine returns false when the socket is not writable', () => {
  const s = new PassThrough();
  s.destroy();
  assert.equal(sendLine(s, { a: 1 }), false);
});

test('closes on an oversized line', async () => {
  const { socket, got, bad } = pair();
  socket.write('x'.repeat(MAX_LINE + 1));
  await new Promise<unknown>((r) => setImmediate(r));
  assert.deepEqual(bad, ['too long']);
  assert.equal(socket.destroyed, true);
  assert.deepEqual(got, []);
});

for (const junk of ['[1]\n', 'nope\n', '"s"\n', 'null\n', '\n', '   \n', '\r\n']) {
  test(`closes on a non-object ${JSON.stringify(junk)}`, async () => {
    const { socket, got, bad } = pair();
    socket.write(junk + '{"a":1}\n');
    await new Promise<unknown>((r) => setImmediate(r));
    assert.equal(bad.length, 1);
    assert.equal(socket.destroyed, true);
    assert.deepEqual(got, []);
  });
}
