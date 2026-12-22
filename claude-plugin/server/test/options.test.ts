import { test } from 'node:test';
import assert from 'node:assert/strict';
import { checkOptions, OPTIONS_ERROR } from '../src/options.ts';

test('checkOptions accepts no options and 2 to 6 non-blank strings of 1 to 80 characters', () => {
  assert.equal(checkOptions(undefined), null);
  assert.equal(checkOptions(['a', 'b']), null);
  assert.equal(checkOptions([' a ', 'x'.repeat(80), 'c', 'd', 'e', 'f']), null);
});

test('checkOptions refuses a blank or white-space-only option', () => {
  for (const options of [
    ['a', ''],
    ['a', ' '],
    ['   ', 'b'],
    ['a', '\t\n'],
    ['a', ' '],
  ]) {
    assert.equal(checkOptions(options), OPTIONS_ERROR, JSON.stringify(options));
  }
  assert.match(OPTIONS_ERROR, /non-blank/);
});
