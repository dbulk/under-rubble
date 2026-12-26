import assert from 'node:assert/strict';
import { test } from 'node:test';
import { covers, isOpen } from '../src/things.ts';

test('a thing covers tiles up and to the right of its bottom left', () => {
  const bed = { what: 'bed', x: 3, y: 5 } as const;
  const door = { what: 'door', x: 3, y: 5 } as const;
  const places = [{ x: 3, y: 5 }, { x: 4, y: 5 }, { x: 3, y: 4 }, { x: 2, y: 5 }, { x: 3, y: 6 }];
  assert.deepEqual(places.map(at => covers(bed, at)), [true, true, false, false, false]);
  assert.deepEqual(places.map(at => covers(door, at)), [true, false, true, false, false]);
});

test('a door is open for anyone in it, going in or coming out', () => {
  const door = { what: 'door', x: 3, y: 5 } as const;
  const [before, inside, far] = [{ x: 2, y: 5 }, { x: 3, y: 5 }, { x: 9, y: 5 }];
  assert.equal(isOpen(door, []), false);
  assert.equal(isOpen(door, [{ at: before, to: before }, { at: far, to: far }]), false);
  assert.equal(isOpen(door, [{ at: before, to: inside }]), true);
  assert.equal(isOpen(door, [{ at: inside, to: before }]), true);
});
