import 'fake-indexeddb/auto';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { beforeEach, test } from 'node:test';
import { IDBFactory } from 'fake-indexeddb';
import { loadCore, type Order, type Sim } from '../../src/core.ts';
import { joinCrowd, split } from '../../src/crowd.ts';
import { keepNew, loadKept, type Kept } from '../../src/keeper.ts';

const core = await loadCore(readFileSync(new URL('../build/wasm/core.wasm', import.meta.url)));
const about = { seed: 1n, miners: 8 };
const any = () => true;

/** A crowd at work, and what it takes to have it carry on. The first of them is given something to do each time, so
 * that there are always new orders. */
function crowd (sim = core.start(1n), orders: Order[] = [], joined = false) {
  const give = (order: Order) => { if (sim.order(order)) orders.push(order); };
  if (!joined) joinCrowd(sim, about.miners, split(about.miners), give);
  const run = (ticks: number) => {
    give({ tick: sim.now() + 1, person: 1, kind: 'dig', x: orders.length, y: 26 });
    sim.tick(ticks);
  };
  return { sim, orders, run };
}

async function reopen (): Promise<Kept> {
  const kept = await loadKept(core, any);
  assert.ok(kept !== undefined && kept !== 'refused');
  return kept;
}

function same (one: Sim, other: Sim): void {
  assert.equal(one.now(), other.now());
  assert.equal(one.hash(), other.hash());
  assert.deepEqual(one.save(), other.save());
}

/** Straight into what's stored */
async function stored<T> (store: string, act: (store: IDBObjectStore) => IDBRequest<T>): Promise<T> {
  const database = await new Promise<IDBDatabase>(resolve => {
    const request = indexedDB.open('under-rubble-core');
    request.onsuccess = () => { resolve(request.result); };
  });
  const request = act(database.transaction(store, 'readwrite').objectStore(store));
  return new Promise(resolve => {
    request.onsuccess = () => {
      database.close();
      resolve(request.result);
    };
  });
}

beforeEach(() => { globalThis.indexedDB = new IDBFactory(); });

test('a world that was kept carries on the same, with every order it was given', async () => {
  assert.equal(await loadKept(core, any), undefined);
  const { sim, orders, run } = crowd();
  const keeper = await keepNew(about, sim, orders);
  for (let i = 0; i < 5; i++) {
    run(150);
    await keeper.save();
  }
  const kept = await reopen();
  assert.deepEqual(kept.about, about);
  assert.deepEqual(kept.orders, JSON.parse(JSON.stringify(orders)));
  same(kept.sim, sim);

  // And so does one carried on from that
  const again = crowd(kept.sim, kept.orders, true);
  again.run(300);
  await kept.keeper.save();
  same((await reopen()).sim, again.sim);
  // The orders alone still come to the same
  const replayed = core.start(1n);
  for (const order of again.orders) assert.ok(replayed.order(order));
  replayed.tick(again.sim.now());
  assert.equal(replayed.hash(), again.sim.hash());
});

test('only chunks that changed since the last save are written', async t => {
  const { sim, orders, run } = crowd();
  const keeper = await keepNew(about, sim, orders);
  run(400);
  await keeper.save();
  const chunks = t.mock.method(sim, 'saveChunk');
  await keeper.save();
  assert.equal(chunks.mock.callCount(), 0);
  const before = new Map(sim.changed().map(({ x, y, changes }) => [`${x},${y}`, changes]));
  run(60);
  const changed = sim.changed().filter(({ x, y, changes }) => before.get(`${x},${y}`) !== changes);
  assert.ok(changed.length > 0);
  await keeper.save();
  assert.deepEqual(chunks.mock.calls.map(call => call.arguments), changed.map(({ x, y }) => [x, y]));
  same((await reopen()).sim, sim);
});

test('a save asked for while one is being written has everything up to then', async () => {
  const { sim, orders, run } = crowd();
  const keeper = await keepNew(about, sim, orders);
  run(100);
  const first = keeper.save();
  run(100);
  await Promise.all([first, keeper.save(), keeper.save()]);
  same((await reopen()).sim, sim);
});

test('two pages with the same world never mix theirs, and the last to save wins', async () => {
  const { sim, orders, run } = crowd();
  run(200);
  await (await keepNew(about, sim, orders)).save();
  const [one, other] = [await reopen(), await reopen()];
  const [left, right] = [crowd(one.sim, one.orders, true), crowd(other.sim, other.orders, true)];
  left.run(500);
  await one.keeper.save();
  right.run(90);
  await other.keeper.save();
  const kept = await reopen();
  same(kept.sim, right.sim);
  assert.equal(kept.orders.length, right.orders.length);
  left.run(40);
  await one.keeper.save();
  same((await reopen()).sim, left.sim);
});

test('a new world takes the place of the last one', async () => {
  const old = crowd();
  old.run(500);
  await (await keepNew(about, old.sim, old.orders)).save();
  const sim = core.start(2n);
  await (await keepNew({ seed: 2n, miners: 0 }, sim, [])).save();
  const kept = await reopen();
  assert.equal(kept.about.seed, 2n);
  assert.deepEqual(kept.orders, []);
  same(kept.sim, sim);
  assert.equal(await loadKept(core, ({ seed }) => seed === 1n), undefined);
});

test('one that is damaged, or has a chunk missing, is refused', async () => {
  const { sim, orders, run } = crowd();
  run(200);
  const keep = async () => { await (await keepNew(about, sim, orders)).save(); };
  await keep();
  const [{ x, y }] = sim.changed();
  await stored('chunks', store => store.delete([y, x]));
  assert.equal(await loadKept(core, any), 'refused');
  await keep();
  const bytes = await stored('chunks', store => store.get([y, x])) as Uint8Array;
  bytes[bytes.length >> 1] ^= 1;
  await stored('chunks', store => store.put(bytes, [y, x]));
  assert.equal(await loadKept(core, any), 'refused');
  await keep();
  same((await reopen()).sim, sim);
});

test('when storage is blocked or fails it says so, what was there stays, and a later save has it all', async t => {
  const { sim, orders, run } = crowd();
  run(100);
  const keeper = await keepNew(about, sim, orders);
  await keeper.save();
  const [tick, hash] = [sim.now(), sim.hash()];
  run(200);
  const full = t.mock.method(IDBObjectStore.prototype, 'put', () => { throw new DOMException('full', 'QuotaExceededError'); });
  await assert.rejects(keeper.save());
  await assert.rejects((await keepNew(about, sim, orders)).save()); // which would have cleared it first
  full.mock.restore();
  const kept = await reopen();
  assert.deepEqual([kept.sim.now(), kept.sim.hash()], [tick, hash]);
  await keeper.save();
  same((await reopen()).sim, sim);

  t.mock.method(indexedDB, 'open', () => { throw new DOMException('blocked', 'SecurityError'); });
  await assert.rejects(loadKept(core, any));
  await assert.rejects(keepNew(about, sim, orders));
});
