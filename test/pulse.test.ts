import assert from 'node:assert/strict';
import { test } from 'node:test';
import { Pulse } from '../src/pulse.ts';

const beats = (strength: number): number => {
  const pulse = new Pulse();
  return Array.from({ length: 60 * 60 }, () => pulse.advance(1 / 60, strength)).filter(Boolean).length;
};

test('it beats quicker the stronger the sign, and not at all without one', () => {
  assert.equal(beats(0), 0);
  assert.ok(beats(0.01) >= 9 && beats(0.01) <= 11);
  assert.ok(beats(1) >= 23 && beats(1) <= 25);
});
