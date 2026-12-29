import assert from 'node:assert/strict';
import { test } from 'node:test';
import { ORDERS, type OrderKind } from '../src/core.ts';
import { readScenario, writeScenario, type Scenario } from '../src/scenario.ts';

const run: Scenario = {
  seed: '18446744073709551615',
  miners: 3,
  ticks: 40,
  hash: '0123456789abcdef',
  orders: [
    { tick: 1, person: 1, kind: 'dig', x: -4, y: 24 },
    { tick: 9, person: 2, kind: 'place', x: 3, y: 23, material: 'earth' },
    { tick: 9, person: 2, kind: 'clear', x: 3, y: 30, size: { wide: 12, tall: 5 } }
  ]
};

test('a scenario is written with an order to a line, and read back the same', () => {
  const text = writeScenario(run);
  assert.deepEqual(readScenario(text), run);
  assert.ok(text.split('\n').includes('    {"tick":1,"person":1,"kind":"dig","x":-4,"y":24},'));
  assert.deepEqual(readScenario(writeScenario({ ...run, orders: [] })), { ...run, orders: [] });
});

test('one written by hand can leave out the hash, and what a kind of order has no use for', () => {
  const text = '{ "seed": "1", "miners": 0, "ticks": 5, "orders": [{ "tick": 2, "person": 1, "kind": "stop" }] }';
  assert.deepEqual(readScenario(text), { seed: '1', miners: 0, ticks: 5, orders: [{ tick: 2, person: 1, kind: 'stop', x: 0, y: 0 }] });
});

test('every kind of order needs the parts it uses', () => {
  const parts = { person: { person: 1 }, tile: { x: 1, y: 2 }, material: { material: 'coal' }, size: { size: { wide: 3, tall: 1 } }, role: { role: 'builder' } };
  for (const kind of Object.keys(ORDERS) as OrderKind[]) {
    const withOnly = (used: readonly (keyof typeof parts)[]) =>
      JSON.stringify({ ...run, orders: [Object.assign({ tick: 1, kind }, ...used.map(part => parts[part]))] });
    readScenario(withOnly(ORDERS[kind]));
    for (const missing of ORDERS[kind]) {
      assert.throws(() => readScenario(withOnly(ORDERS[kind].filter(part => part !== missing))), /\/orders\/0 must have/, `${kind} without ${missing}`);
    }
  }
});

test('one that makes no sense is refused, and says why', () => {
  const refused = (change: object, why: RegExp) => { assert.throws(() => readScenario(JSON.stringify({ ...run, ...change })), why); };
  refused({ seed: undefined }, /^Error: It must have required property 'seed'/);
  refused({ seed: 1 }, /\/seed must be string/);
  refused({ seed: '18446744073709551616' }, /\/seed must be less/);
  refused({ ticks: 0 }, /\/ticks must be >= 1/);
  refused({ extra: 1 }, /additional properties/);
  refused({ orders: [{ ...run.orders[0], kind: 'fly' }] }, /\/orders\/0\/kind must be .*: walk, dig/);
  refused({ orders: [{ ...run.orders[0], tick: 0 }] }, /\/orders\/0\/tick must be >= 1/);
  refused({ orders: [{ ...run.orders[0], x: 1.5 }] }, /\/orders\/0\/x must be integer/);
  refused({ orders: [{ ...run.orders[2], size: { wide: 65, tall: 5 } }] }, /\/orders\/0\/size\/wide must be <= 64/);
  refused({ orders: [{ ...run.orders[2], size: { wide: 5 } }] }, /\/orders\/0\/size must have required property 'tall'/);
  assert.throws(() => readScenario('{'), SyntaxError);
});
