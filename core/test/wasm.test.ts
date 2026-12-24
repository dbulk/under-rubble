import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { loadCore } from '../../src/core.ts';

const read = (path: string) => readFileSync(new URL(path, import.meta.url));
const core = () => loadCore(read('../build/wasm/core.wasm'));

test('the WebAssembly build makes the same land as the native one, whatever order it is made in', async () => {
  const start = await core();
  const replays = read('replays.txt').toString().trim().split('\n').map(line => line.split(' '));
  assert.ok(replays.length > 0);
  for (const [what, seed, ...rest] of replays) {
    assert.equal(what, 'land');
    const [x, y, wide, tall] = rest.map(Number);
    const forwards = start(BigInt(seed));
    const backwards = start(BigInt(seed));
    for (let column = wide - 1; column >= 0; column--) {
      for (let row = tall - 1; row >= 0; row--) backwards.look(x + column, y + row);
    }
    for (const world of [forwards, backwards]) {
      assert.equal(world.landHash(x, y, wide, tall), rest[4], `seed ${seed}, from ${x}, ${y}`);
      world.free();
    }
  }
});

test('a dug tile is seen from TypeScript, and changes the hash', async () => {
  const world = (await core())(1n);
  const before = world.hash();
  const at = world.look(-1, 4).front.findIndex(tile => tile !== 0);
  world.set(-32 + at % 32, 4 * 32 + Math.floor(at / 32), 0, 1);
  assert.equal(world.look(-1, 4).front[at], 0);
  assert.notEqual(world.hash(), before);
  world.free();
});
