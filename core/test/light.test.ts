import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { CHUNK, loadCore } from '../../src/core.ts';
import { LIGHT_REACH, lightIn } from '../../src/light.ts';
import { keyOf, type Piece } from '../../src/watch.ts';

const core = await loadCore(readFileSync(new URL('../build/wasm/core.wasm', import.meta.url)));

test('light reaches the same number of tiles as in the C++', () => {
  const [, reach] = /lightReach = (\d+)/.exec(readFileSync(new URL('../src/light.hpp', import.meta.url), 'utf8'))!;
  assert.equal(LIGHT_REACH, Number(reach));
});

test('a torch lights a tunnel as far as light reaches, across the edge of a chunk, and not through a wall', () => {
  const stone = 2;
  const chunks = new Map<string, Piece>();
  for (const x of [0, 1]) {
    const front = new Uint8Array(CHUNK * CHUNK).fill(stone);
    front.fill(0, 5 * CHUNK, 6 * CHUNK);
    const things = x === 0 ? [{ what: 'torch', x: CHUNK - 2, y: 5 } as const] : [];
    chunks.set(keyOf(x, 0), { x, y: 0, front, back: new Uint8Array(CHUNK * CHUNK).fill(stone), things, piles: [] });
  }
  const lit = (x: number) => lightIn(x, 0, chunks).flatMap((on, i) => on ? [i - 5 * CHUNK] : []);
  assert.deepEqual(lit(0), Array.from({ length: LIGHT_REACH + 2 }, (_, i) => CHUNK - 2 - LIGHT_REACH + i));
  assert.deepEqual(lit(1), Array.from({ length: LIGHT_REACH - 1 }, (_, i) => i));
  chunks.get(keyOf(1, 0))!.front[5 * CHUNK] = stone;
  assert.deepEqual(lit(1), []);
});

test('the sky is lit, and deep down is dark', () => {
  const sim = core.start(1n);
  const seen = (y: number) => {
    const { front, back } = sim.look(0, y);
    return lightIn(0, y, new Map([[keyOf(0, y), { x: 0, y, front: new Uint8Array(front), back: new Uint8Array(back), things: [], piles: [] }]]));
  };
  assert.ok(seen(-6).every(Boolean));
  assert.ok(!seen(20).some(Boolean));
  sim.free();
});
