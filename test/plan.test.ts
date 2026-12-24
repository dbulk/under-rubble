import assert from 'node:assert/strict';
import { test } from 'node:test';
import type { Job, Person, Plan } from '../src/core.ts';
import { planLines } from '../src/plan.ts';

const person: Person = { number: 1, doing: 'digging', at: { x: 0, y: 20 }, to: { x: 1, y: 20 }, part: 0, lasts: 6, jobs: 1, carrying: 3 };
const plan: Plan = { path: [{ x: 1, y: 20 }], jobs: [], closest: undefined, tries: 0, sight: 12 };

test('a plan says what they are at, how the search goes, and each job', () => {
  const jobs: Job[] = [{ kind: 'dig', x: 9, y: 20 }, { kind: 'place', x: 1, y: 2, material: 'coal' }];
  assert.deepEqual(planLines(person, { ...plan, jobs, closest: 8, tries: 2 }), [
    'at 0, 20, digging 1, 20',
    'carrying 3, sees 12 tiles',
    '1 steps planned, 2 jobs',
    'got within about 8 steps, and has looked 2 times since without getting closer',
    '1. dig 9, 20',
    '2. place 1, 2 coal'
  ]);
});

test('a wait to place something is told apart from a search', () => {
  const jobs: Job[] = [{ kind: 'place', x: 1, y: 2, material: 'coal' }];
  assert.ok(planLines(person, { ...plan, jobs, tries: 5 }).includes('has waited 5 ticks for someone in the way'));
});

test('a long list of jobs is cut short', () => {
  const jobs = Array.from({ length: 50 }, (_, x): Job => ({ kind: 'dig', x, y: 1 }));
  assert.equal(planLines(person, { ...plan, jobs }).pop(), 'and 38 more');
});
