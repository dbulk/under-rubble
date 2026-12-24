import assert from 'node:assert/strict';
import { test } from 'node:test';
import { carriedLines } from '../src/carried.ts';

test('each material is listed once, the most first, with the slots left', () => {
  const stacks = [{ material: 'coal', count: 4 }, { material: 'earth', count: 99 }, { material: 'earth', count: 21 }] as const;
  assert.deepEqual(carriedLines({ slots: 16, stacks }), ['carrying 124, 13 of 16 slots left', '120 earth', '4 coal']);
});

test('someone with nothing has every slot left', () => {
  assert.deepEqual(carriedLines({ slots: 16, stacks: [] }), ['carrying 0, 16 of 16 slots left']);
});
