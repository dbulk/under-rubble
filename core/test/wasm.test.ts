import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { loadCore } from '../../src/core.ts';

const read = (path: string) => readFileSync(new URL(path, import.meta.url));

test('the WebAssembly build replays the same as the native one', async () => {
  const start = await loadCore(read('../build/wasm/core.wasm'));
  const replays = read('replays.txt').toString().trim().split('\n').map(line => line.split(' '));
  assert.ok(replays.length > 0);
  for (const [seed, ticks, hash] of replays) {
    const sim = start(BigInt(seed));
    sim.tick(Number(ticks));
    assert.equal(sim.hash(), hash, `seed ${seed}, ${ticks} ticks`);
    sim.free();
  }
});
