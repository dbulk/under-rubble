import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { Busywork } from '../../src/busywork.ts';
import { loadCore, type Order, type Sim } from '../../src/core.ts';
import { Playback } from '../../src/playback.ts';
import type { Scenario } from '../../src/scenario.ts';

const core = await loadCore(readFileSync(new URL('../build/wasm/core.wasm', import.meta.url)));
const MINERS = 6;
const TICKS = 400;

/** Gives orders and keeps them, as the page does */
function keeper (sim: Sim): { readonly orders: Order[], readonly give: (order: Order) => void } {
  const orders: Order[] = [];
  return { orders, give: order => { if (sim.order(order)) orders.push(order); } };
}

/** A busy crowd, and someone given orders by hand, one of them while it's paused at the end. Returns the hash
 * at every tick too. */
function record (): { readonly scenario: Scenario, readonly hashes: string[] } {
  const sim = core.start(1n);
  const { orders, give } = keeper(sim);
  const busywork = new Busywork(sim, MINERS, give);
  const hashes: string[] = [];
  const { x, y } = sim.person(1)!.at;
  while (sim.now() < TICKS) {
    if (sim.now() === 100) give({ tick: 101, person: 1, kind: 'dig', x: x + 5, y: y + 5 });
    if (sim.now() === 150) give({ tick: 151, person: 1, kind: 'clear', x: x + 3, y: y + 8, size: { wide: 6, tall: 3 } });
    busywork.give();
    sim.tick();
    hashes.push(sim.hash());
  }
  give({ tick: TICKS + 1, person: 1, kind: 'walk', x, y });
  const scenario = { seed: '1', miners: MINERS, ticks: TICKS, hash: sim.hash(), orders };
  sim.free();
  return { scenario, hashes };
}

test('a scenario played back is the same at every tick, and ends the same', () => {
  const { scenario, hashes } = record();
  assert.notEqual(scenario.hash, hashes[hashes.length - 1]); // as an order still to come counts
  const sim = core.start(1n);
  const { orders, give } = keeper(sim);
  const playback = new Playback(sim, scenario, give);
  for (const hash of hashes) {
    playback.before();
    sim.tick();
    assert.equal(sim.hash(), hash);
    assert.equal(playback.after(), sim.now() === TICKS);
  }
  assert.equal(sim.hash(), scenario.hash);
  assert.deepEqual(orders, scenario.orders); // so it can be kept again

  // All of them given at the start, as the lab does, comes to the same
  const lab = core.start(1n);
  for (const order of scenario.orders) assert.ok(lab.order(order));
  lab.tick(TICKS);
  assert.equal(lab.hash(), scenario.hash);
  lab.free();

  // Its miners are kept busy from there, and nobody joins again
  const busywork = new Busywork(sim, MINERS, give, true);
  for (let i = 0; i < 400; i++) {
    busywork.give();
    sim.tick();
  }
  const more = orders.slice(scenario.orders.length);
  assert.ok(more.some(({ kind }) => kind === 'dig'));
  assert.ok(more.every(({ kind }) => kind !== 'join'));
  sim.free();
});

test('orders for the same tick are given in the order they are in the file', () => {
  const orders = [
    { tick: 5, person: 1, kind: 'dig', x: 0, y: 24 },
    { tick: 2, person: 1, kind: 'dig', x: 3, y: 25 },
    { tick: 5, person: 1, kind: 'stop', x: 0, y: 0 }
  ] as const;
  const sim = core.start(1n);
  const given: Order[] = [];
  const playback = new Playback(sim, { seed: '1', miners: 0, ticks: 9, orders }, order => { given.push(order); });
  playback.before();
  assert.deepEqual(given, []);
  sim.tick(4);
  playback.before();
  assert.deepEqual(given, [orders[1], orders[0], orders[2]]);
  sim.free();
});
