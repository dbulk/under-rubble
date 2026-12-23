import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { beforeEach, test } from 'node:test';
import { makesTable, MyScores, placeOf } from '../src/scores.ts';
import { load, save } from '../src/storage.ts';

beforeEach(() => {
  const items = new Map<string, string>();
  Object.defineProperty(globalThis, 'localStorage', {
    configurable: true,
    value: {
      getItem: (key: string) => items.get(key) ?? null,
      setItem: (key: string, value: string) => { items.set(key, value); }
    }
  });
});

const table = (...scores: number[]): Array<{ initials: string, score: number }> => scores.map((score) => ({ initials: 'ABC', score }));
const full = table(100, 90, 80, 70, 60, 50, 40, 30, 20, 10);

test('keeps the ten best, highest first, and says where a new one is', () => {
  const mine = new MyScores();
  assert.equal(mine.best, 0);
  for (let i = 1; i <= 10; i++) {
    assert.equal(mine.add(i * 10, i), 0);
  }
  assert.equal(mine.add(5, 11), -1);
  assert.equal(mine.add(50, 12), 6); // after the one that was there first
  assert.equal(mine.entries.length, 10);
  assert.equal(mine.best, 100);
  assert.deepEqual(new MyScores().entries, mine.entries);
});

test('two tabs keep each other\'s scores', () => {
  const one = new MyScores();
  const two = new MyScores();
  one.add(100, 1);
  assert.equal(two.add(50, 2), 1);
  assert.equal(one.add(70, 3), 1);
  two.refresh();
  assert.deepEqual(two.entries.map(({ score }) => score), [100, 70, 50]);
  assert.deepEqual(new MyScores().entries, two.entries);
});

test('scores last until the page closes when storage is blocked', () => {
  Object.defineProperty(globalThis, 'localStorage', { configurable: true, get: () => { throw new Error('blocked'); } });
  const mine = new MyScores();
  mine.add(100, 1);
  mine.add(50, 2);
  mine.refresh();
  assert.deepEqual(mine.entries.map(({ score }) => score), [100, 50]);
});

test('nothing is not a score', () => {
  const mine = new MyScores();
  assert.equal(mine.add(0, 1), -1);
  assert.deepEqual(mine.entries, []);
  assert.ok(!makesTable({ week: [], all: [] }, 0));
});

test('anything else in storage is ignored', () => {
  save('mine', [{ score: 'lots', at: 1 }, null, 7, { score: 30, at: 2 }]);
  assert.deepEqual(new MyScores().entries, [{ score: 30, at: 2 }]);
  save('mine', 'what');
  assert.deepEqual(new MyScores().entries, []);
  assert.equal(load('mine'), 'what');
});

test('a score makes a table with room, or by beating its last', () => {
  assert.ok(makesTable({ week: table(500), all: full }, 5));
  assert.ok(makesTable({ week: full, all: full }, 11));
  assert.ok(!makesTable({ week: full, all: full }, 10));
});

test('of equal scores, the new one is last', () => {
  assert.equal(placeOf(table(50, 50, 40), { initials: 'ABC', score: 50 }), 1);
  assert.equal(placeOf(full, { initials: 'XYZ', score: 50 }), -1);
});

test('scores.json sets both limits, for a page to check scores by', () => {
  const { boards } = JSON.parse(readFileSync(new URL('../src/public/scores.json', import.meta.url), 'utf8')) as
    { boards: Record<string, { most: number, perSecond: number }> };
  assert.deepEqual(Object.keys(boards), ['main']);
  assert.ok(boards.main.most > 0 && boards.main.perSecond > 0);
});
