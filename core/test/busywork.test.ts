import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { Busywork, ground } from '../../src/busywork.ts';
import { loadCore } from '../../src/core.ts';

const core = await loadCore(readFileSync(new URL('../build/wasm/core.wasm', import.meta.url)));

for (const reopened of [false, true]) {
  test(`someone who has built a house goes back to digging without breaking it${reopened ? ', after the page is opened again' : ''}`, () => {
    for (const seed of [1n, 2n, 3n]) {
      const sim = core.start(seed);
      const order = (each: Parameters<typeof sim.order>[0]) => { sim.order(each); };
      let busywork = new Busywork(sim, 1, order);
      sim.order({ tick: 1, person: 1, kind: 'give', x: 0, y: 0, material: 'coal' });
      sim.order({ tick: 1, person: 1, kind: 'unload', x: 0, y: 0 });
      const run = (ticks: number) => {
        for (let i = 0; i < ticks; i++) {
          busywork.give();
          sim.tick();
        }
      };
      run(100);
      const x = 24;
      const y = ground(sim, x) - 5;
      sim.order({ tick: sim.now() + 1, person: 2, kind: 'house', x, y, material: 'earth', size: { wide: 5, tall: 5 } });
      const whole = () => [y, y + 4].every(floor => sim.roomAt(x, floor) !== undefined);
      const building = () => sim.plan(2)!.jobs.some(({ kind }) => kind === 'hall' || kind === 'home');
      run(2);
      while (building() && sim.now() < 10000) run(1);
      assert.ok(whole(), `seed ${seed}`);
      if (reopened) busywork = new Busywork(sim, 1, order, true);
      run(2000);
      assert.ok(whole(), `seed ${seed}, after`);
      sim.free();
    }
  });
}
