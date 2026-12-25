import assert from 'node:assert/strict';
import { test } from 'node:test';
import type { Job, Person, Plan } from '../src/core.ts';
import { summary } from '../src/plan.ts';

const person: Person = { number: 1, doing: 'digging', at: { x: 0, y: 20 }, to: { x: 1, y: 20 }, part: 0, lasts: 6, jobs: 1, carrying: 3, tool: 'hands' };
const plan: Plan = { path: [{ x: 1, y: 20 }], jobs: [], closest: undefined, tries: 0, waited: 0, uses: 0, sight: 12 };

test('a plan says what they are at, and how the search goes', () => {
  assert.deepEqual(summary(person, { ...plan, jobs: [{ kind: 'dig', x: 9, y: 20 }], closest: 8, tries: 2 }), {
    doing: 'Digging 1, 20',
    facts: [['At', '0, 20'], ['Digs with', 'bare hands'], ['Steps planned', '1'], ['Sees', '12 tiles'], ['Got within about', '8 steps']],
    note: 'Looked 2 times without getting closer'
  });
});

test('a wait to place something is told apart from a search', () => {
  const jobs: Job[] = [{ kind: 'place', x: 1, y: 2, material: 'coal' }];
  assert.equal(summary(person, { ...plan, jobs, waited: 5 }).note, 'Has waited 5 ticks for someone in the way');
  assert.equal(summary(person, { ...plan, jobs }).note, undefined);
});
