import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { loadCore, type Sim } from '../../src/core.ts';
import { Watch, holds } from '../../src/watch.ts';

const core = await loadCore(readFileSync(new URL('../build/wasm/core.wasm', import.meta.url)));

/** Told to dig straight down, which changes the land */
function digging (): Sim {
  const sim = core.start(1n);
  const { x, y } = sim.person(1)!.at;
  for (let deep = 1; deep <= 4; deep++) sim.order({ tick: 1, person: 1, kind: 'dig', x, y: y + deep });
  return sim;
}

test('chunks are sent once, from the middle out, and again only when they change', () => {
  const sim = digging();
  const { x, y } = sim.person(1)!.at;
  const [chunkX, chunkY] = [Math.floor(x / 32), Math.floor((y + 1) / 32)];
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
  const at = (y + 1 - chunkY * 32) * 32 + x - chunkX * 32;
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
  for (let i = 0; i < 200; i++) {
    watch.move({ left: i % 23 * 5 - 60, top: i % 11 - 3, wide: 1 + i % 6, tall: 1 + i % 4 });
    looked += [...watch.news()].length;
    watched.tick();
    alone.tick();
    assert.equal(watched.hash(), alone.hash());
  }
  assert.ok(looked > 200);
  watched.free();
  alone.free();
});
