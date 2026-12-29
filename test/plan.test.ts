import assert from 'node:assert/strict';
import { test } from 'node:test';
import type { Job, Person, Plan } from '../src/core.ts';
import { summary } from '../src/plan.ts';

const person: Person = { number: 1, doing: 'digging', at: { x: 0, y: 20 }, to: { x: 1, y: 20 }, part: 0, lasts: 6, jobs: 1, carrying: 3, tool: 'hands', role: 'none', needs: { tiredness: 20, hunger: 10 } };
const plan: Plan = { path: [{ x: 1, y: 20 }], jobs: [], closest: undefined, tries: 0, waited: 0, sight: 12, slower: 0 };

test('a plan says what they are at, and how the search goes', () => {
  assert.deepEqual(summary(person, { ...plan, jobs: [{ kind: 'dig', x: 9, y: 20 }], closest: 8, tries: 2 }), {
    doing: 'Digging 1, 20',
    facts: [['Role', 'none'], ['At', '0, 20'], ['Digs with', 'bare hands'], ['Tiredness', '20%'], ['Hunger', '10%'], ['Steps planned', '1'], ['Sees', '12 tiles'], ['Got within about', '8 steps']],
    note: 'Looked 2 times without getting closer'
  });
});

test('a wait to place something is told apart from a search', () => {
  const jobs: Job[] = [{ kind: 'place', x: 1, y: 2, material: 'coal' }];
  assert.equal(summary(person, { ...plan, jobs, waited: 5 }).note, 'Has waited 5 ticks for someone in the way');
  assert.equal(summary(person, { ...plan, jobs }).note, undefined);
});

test('a goal that was given up on says why', () => {
  const gaveUp = { tick: 900, goal: 'home', x: 4, y: 18, lacks: 'coal' } as const;
  assert.equal(summary(person, { ...plan, gaveUp }).note, 'Gave up on the home at 4, 18, at tick 900: couldn\'t get any coal');
  assert.equal(summary(person, { ...plan, gaveUp: { ...gaveUp, lacks: undefined } }).note, 'Gave up on the home at 4, 18, at tick 900: got no further with it');
});

test('someone asleep says where, and someone tired how much slower they are', () => {
  const asleep = { ...person, doing: 'sleeping' } as const;
  assert.equal(summary(asleep, { ...plan, jobs: [{ kind: 'sleep', x: 0, y: 20, way: 'house' }] }).doing, 'Asleep on a floor indoors');
  assert.equal(summary({ ...person, doing: 'eating' }, { ...plan, jobs: [{ kind: 'eat', x: 0, y: 20, way: 'bag-fruit' }] }).doing, 'Eating fruit they brought');
  const { facts } = summary({ ...person, needs: { tiredness: 100, hunger: 10 } }, { ...plan, slower: 50 });
  assert.ok(facts.some(([name, value]) => name === 'Tiredness' && value === '100%'));
  assert.ok(facts.some(([name, value]) => name === 'Works' && value === '50% slower'));
});

test('someone who starved is said to have', () => {
  assert.deepEqual(summary({ ...person, doing: 'dead' }, plan), { doing: 'Starved', facts: [['At', '0, 20']], note: undefined });
});
