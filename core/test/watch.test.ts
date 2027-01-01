import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { ROLES, loadCore, readCrowd, readEveryone, type Order, type Sim } from '../../src/core.ts';
import { USUAL, joinCrowd, readShares, split, writeShares } from '../../src/crowd.ts';
import { Watch, holds } from '../../src/watch.ts';

const core = await loadCore(readFileSync(new URL('../build/wasm/core.wasm', import.meta.url)));

/** Told to dig down beside the chest, which changes the land */
function digging (): Sim {
  const sim = core.start(1n);
  const { x, y } = sim.person(1)!.at;
  for (let deep = 1; deep <= 4; deep++) sim.order({ tick: 1, person: 1, kind: 'dig', x: x + 1, y: y + deep });
  return sim;
}

test('chunks are sent once, from the middle out, and again only when they change', () => {
  const sim = digging();
  const { x, y } = sim.person(1)!.at;
  const [chunkX, chunkY] = [Math.floor((x + 1) / 32), Math.floor((y + 1) / 32)];
  const watch = new Watch(sim);
  assert.deepEqual([...watch.news()], []);
  const area = { left: chunkX - 2, top: chunkY - 1, wide: 5, tall: 3 };
  watch.move(area);
  const first = [...watch.news()];
  assert.equal(first.length, 15);
  assert.deepEqual([first[0].x, first[0].y], [chunkX, chunkY]);
  assert.ok(first.every(piece => holds(area, piece)));
  assert.deepEqual([...watch.news()], []);

  sim.tick(7); // as long as the first tile takes
  const changed = [...watch.news()];
  assert.deepEqual(changed.map(piece => [piece.x, piece.y]), [[chunkX, chunkY]]);
  const at = (y + 1 - chunkY * 32) * 32 + x + 1 - chunkX * 32;
  assert.notEqual(first[0].front[at], 0);
  assert.equal(changed[0].front[at], 0);
  assert.deepEqual([...watch.news()], []);
  sim.free();
});

test('stopping partway leaves the rest for next time', () => {
  const watch = new Watch(core.start(1n));
  watch.move({ left: 0, top: 0, wide: 3, tall: 3 });
  const seen = new Set<string>();
  let turns = 0;
  for (; seen.size < 9 && turns < 20; turns++) {
    for (const { x, y } of watch.news()) {
      seen.add(`${x},${y}`);
      break;
    }
  }
  assert.equal(turns, 9);
  assert.deepEqual([...watch.news()], []);
});

test('moving sends only what came into view, and what left it is sent again on coming back', () => {
  const watch = new Watch(core.start(1n));
  watch.move({ left: 0, top: 0, wide: 3, tall: 2 });
  assert.equal([...watch.news()].length, 6);
  watch.move({ left: 1, top: 0, wide: 3, tall: 2 });
  assert.deepEqual([...watch.news()].map(({ x }) => x), [3, 3]);
  watch.move({ left: 0, top: 0, wide: 3, tall: 2 });
  assert.deepEqual([...watch.news()].map(({ x }) => x), [0, 0]);
});

test('moving the view never changes the hash', () => {
  const watched = digging();
  const alone = digging();
  const watch = new Watch(watched);
  let looked = 0;
  let met = 0;
  for (let i = 0; i < 200; i++) {
    watch.move({ left: i % 23 * 5 - 60, top: i % 11 - 3, wide: 1 + i % 6, tall: 1 + i % 4 });
    looked += [...watch.news()].length;
    met += readCrowd(watch.crowd()).people.length;
    watched.tick();
    alone.tick();
    assert.equal(watched.hash(), alone.hash());
  }
  assert.ok(looked > 200);
  assert.ok(met > 0);
  watched.free();
  alone.free();
});

test('everyone in the chunks being watched is sent, with the chest, and nobody else', () => {
  const sim = core.start(1n);
  const { x, y } = sim.person(1)!.at;
  const join = { tick: 1, person: 0, kind: 'join' } as const;
  sim.order({ ...join, x: x + 1, y });
  sim.order({ ...join, x: x + 200, y: y - 100 });
  sim.order({ tick: 1, person: 1, kind: 'dig', x: x + 1, y: y + 1 });
  sim.order({ tick: 1, person: 1, kind: 'unload', x: 0, y: 0 });
  const watch = new Watch(sim);
  assert.deepEqual(readCrowd(watch.crowd()), { people: [], chest: undefined });
  watch.move({ left: Math.floor(x / 32) - 1, top: Math.floor(y / 32) - 1, wide: 3, tall: 3 });
  sim.tick(4);
  const { people, chest } = readCrowd(watch.crowd());
  assert.deepEqual([...people].sort((a, b) => a.number - b.number), [sim.person(1), sim.person(2)]);
  assert.deepEqual(chest, { at: { x, y }, holding: 0 });
  sim.tick(20);
  assert.deepEqual(readCrowd(watch.crowd()).chest, { at: { x, y }, holding: 1 });
  watch.move({ left: 1000, top: 0, wide: 3, tall: 3 });
  assert.equal(readCrowd(watch.crowd()).chest, undefined);
  sim.free();
});

test('a crowd is split by the shares it is given, and does the same again from its orders alone', () => {
  const sim = core.start(1n);
  const orders: Order[] = [];
  joinCrowd(sim, 30, split(30, { none: 1, builder: 3, miner: 5, farmer: 1 }), order => { if (sim.order(order)) orders.push(order); });
  const TICKS = 4000; // enough for a few trips each
  sim.tick(TICKS);
  const { people, chest } = readCrowd(sim.crowd(-20, -20, 40, 40));
  assert.equal(people.length, 31);
  assert.deepEqual(ROLES.map(role => people.filter(each => each.role === role).length), [4, 9, 15, 3]); // with the first
  assert.ok(chest !== undefined && chest.holding > 100, `brought ${chest?.holding}`);
  const everyone = readEveryone(sim.everyone());
  assert.deepEqual(everyone, everyone.map(({ number }) => sim.person(number)));
  assert.deepEqual(everyone.map(({ number }) => number), Array.from({ length: 31 }, (_, i) => i + 1));
  const again = core.start(1n);
  for (const order of orders) again.order(order);
  again.tick(TICKS);
  assert.equal(again.hash(), sim.hash());
  sim.free();
  again.free();
});

test('shares are the same after going through the address, and hold for any part of a crowd', () => {
  const shares = { none: 0, builder: 20, miner: 75, farmer: 5 };
  assert.deepEqual(readShares(writeShares(shares)), shares);
  assert.deepEqual(readShares(null), USUAL);
  assert.deepEqual(readShares('miner:x,king:3,farmer:2'), { none: 0, builder: 0, miner: 0, farmer: 2 });
  const roles = split(1000, shares);
  for (const count of [100, 500, 1000]) {
    assert.deepEqual(ROLES.map(role => roles.slice(0, count).filter(each => each === role).length), ROLES.map(role => shares[role] * count / 100));
  }
  assert.deepEqual(split(3, { none: 0, builder: 0, miner: 0, farmer: 0 }), ['none', 'none', 'none']);
});

test('a crowd with no roles is idle', () => {
  const sim = core.start(1n);
  joinCrowd(sim, 6, [], order => { sim.order(order); });
  sim.tick(1000);
  assert.equal(sim.person(7)!.role, 'none');
  assert.equal(readCrowd(sim.crowd(-20, -20, 40, 40)).chest?.holding, 0);
  sim.free();
});
