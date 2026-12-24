import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { loadCore, type OrderKind } from '../../src/core.ts';

const read = (path: string) => readFileSync(new URL(path, import.meta.url));
const core = () => loadCore(read('../build/wasm/core.wasm'));

test('the WebAssembly build replays the same as the native one', async () => {
  const start = await core();
  const replays = read('replays.txt').toString().trim().split('\n');
  assert.ok(replays.some(line => line.startsWith('land')) && replays.some(line => line.startsWith('run')));
  for (const line of replays) {
    const [what, seed, ...rest] = line.split(' ');
    const expected = rest.pop();
    const sim = start(BigInt(seed));
    if (what === 'land') {
      const [x, y, wide, tall] = rest.map(Number);
      assert.equal(sim.landHash(x, y, wide, tall), expected, line);
    } else {
      const [ticks, ...orders] = rest;
      for (const order of orders) {
        const [tick, person, kind, x, y] = order.split(':');
        assert.ok(sim.order({ tick: Number(tick), person: Number(person), kind: kind as OrderKind, x: Number(x), y: Number(y) }));
      }
      sim.tick(Number(ticks));
      assert.equal(sim.hash(), expected, line);
    }
    sim.free();
  }
});

test('an order can be given and watched from TypeScript', async () => {
  const sim = (await core())(1n);
  const { x, y } = sim.person(1)!.at;
  const tile = () => sim.look(Math.floor(x / 32), Math.floor((y + 1) / 32)).front[((y + 1) & 31) * 32 + (x & 31)];
  assert.notEqual(tile(), 0);
  assert.equal(sim.person(2), undefined);
  assert.equal(sim.order({ tick: 0, person: 1, kind: 'dig', x, y: y + 1 }), false);
  assert.equal(sim.order({ tick: 1, person: 1, kind: 'dig', x, y: y + 1 }), true);
  sim.tick(4);
  assert.deepEqual(sim.person(1), { doing: 'digging', at: { x, y }, to: { x, y: y + 1 }, part: 0.5, jobs: 1 });
  sim.tick(20);
  assert.equal(tile(), 0);
  assert.equal(sim.person(1)!.at.y, y + 1);
  sim.free();
});
