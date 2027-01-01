import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { CARRIED, CHUNK, DOING, JOBS, NEEDS, ORDERS, REFUSALS, RECIPES, ROLES, THINGS, TILES, TOOLS, labLine, loadCore, readCrowd, type Material, type OrderKind, type Role } from '../../src/core.ts';

const read = (path: string) => readFileSync(new URL(path, import.meta.url));
const core = () => loadCore(read('../build/wasm/core.wasm'));

test('the WebAssembly build replays the same as the native one', async () => {
  const { start, load } = await core();
  const replays = read('replays.txt').toString().trim().split('\n');
  for (const what of ['land', 'run', 'save']) assert.ok(replays.some(line => line.startsWith(what)));
  for (const line of replays) {
    const [what, seed, ...rest] = line.split(' ');
    const expected = rest.pop();
    let sim = start(BigInt(seed));
    if (what === 'land') {
      const [x, y, wide, tall] = rest.map(Number);
      assert.equal(sim.landHash(x, y, wide, tall), expected, line);
    } else {
      const [ticks, ...orders] = rest;
      for (const order of orders) {
        const [tick, person, kind, x, y, ...rest] = order.split(':');
        const size = (ORDERS[kind as OrderKind] as readonly string[]).includes('size') ? { wide: Number(rest.shift()), tall: Number(rest.shift()) } : undefined;
        const takesRole = kind === 'role';
        const [last] = rest;
        assert.ok(sim.order({ tick: Number(tick), person: Number(person), kind: kind as OrderKind, x: Number(x), y: Number(y), ...takesRole ? { role: last as Role } : { material: last as Material | undefined }, size }));
      }
      // Saved and loaded again now and then, which should make no difference
      while (sim.now() < Number(ticks)) {
        sim.tick(Math.min(37, Number(ticks) - sim.now()));
        const loaded = load(sim.save());
        assert.ok(loaded);
        sim.free();
        sim = loaded;
      }
      // A save ends in a checksum. The same one as the native build's means that either can load it.
      const checksum = Buffer.from(sim.save().slice(-8)).readBigUInt64LE().toString(16).padStart(16, '0');
      const found = what === 'run' ? sim.hash() : checksum;
      assert.equal(found, expected, line);
    }
    sim.free();
  }
});

test('an order can be given and watched from TypeScript', async () => {
  const sim = (await core()).start(1n);
  const { x, y } = sim.person(1)!.at;
  // Beside them, as the chest stands on what's under them
  const tile = () => sim.look(Math.floor((x + 1) / 32), Math.floor((y + 1) / 32)).front[((y + 1) & 31) * 32 + ((x + 1) & 31)];
  assert.notEqual(tile(), 0);
  assert.equal(sim.person(2), undefined);
  assert.equal(sim.order({ tick: 0, person: 1, kind: 'dig', x: x + 1, y: y + 1 }), false);
  assert.equal(sim.order({ tick: 1, person: 1, kind: 'dig', x: x + 1, y: y + 1 }), true);
  assert.equal(sim.preview({ tick: 1, person: 1, kind: 'dig', x, y: y + 1 }).refused, 'chest');
  sim.tick(4);
  const { needs, ...person } = sim.person(1)!;
  assert.ok(needs.tiredness >= 0 && needs.tiredness <= 50);
  assert.deepEqual(person, { number: 1, doing: 'digging', at: { x, y }, to: { x: x + 1, y: y + 1 }, part: 0.5, lasts: 6, jobs: 1, carrying: 0, tool: 'hands', role: 'none' });
  sim.tick(20);
  assert.equal(tile(), 0);
  assert.equal(sim.person(1)!.carrying, 1);
  sim.free();
});

test('what someone means to do can be seen, and seeing it changes nothing', async () => {
  const { start } = await core();
  const [sim, alone] = [start(1n), start(1n)];
  assert.equal(sim.plan(2), undefined);
  assert.deepEqual(sim.plan(1), { path: [], jobs: [], closest: undefined, tries: 0, waited: 0, sight: 12, slower: 0 });
  const { x, y } = sim.person(1)!.at;
  const wanted = [
    { kind: 'dig', x: x + 6, y: y + 6 },
    { kind: 'walk', x, y },
    { kind: 'unload', x, y },
    { kind: 'place', x, y, material: 'coal' },
    { kind: 'clear', x: x + 3, y, size: { wide: 4, tall: 2 } }
  ] as const;
  for (const job of wanted) {
    const order = { tick: 1, person: 1, ...job };
    assert.ok(sim.order(order) && alone.order(order));
  }
  sim.tick();
  alone.tick();
  const { path, jobs, closest } = sim.plan(1)!;
  assert.deepEqual(jobs, wanted);
  assert.ok(closest !== undefined && closest > 0);
  // The next step is the first, and each is beside the one before
  let last = sim.person(1)!.doing === 'moving' ? sim.person(1)!.to : { x, y };
  assert.ok(path.length > 0);
  for (const step of path) {
    assert.ok(Math.abs(step.x - last.x) <= 1 && Math.abs(step.y - last.y) <= 1);
    last = step;
  }
  for (let i = 0; i < 300; i++) {
    sim.plan(1);
    sim.tick();
    alone.tick();
  }
  assert.equal(sim.hash(), alone.hash());
  sim.free();
  alone.free();
});

test('what someone carries can be seen, and changes as they dig, place and unload', async () => {
  const sim = (await core()).start(1n);
  const { x, y } = sim.person(1)!.at;
  const give = (kind: OrderKind, toX: number, toY: number, material?: Material) => {
    assert.ok(sim.order({ tick: sim.now() + 1, person: 1, kind, x: toX, y: toY, material }));
    sim.tick(100);
    assert.equal(sim.person(1)!.jobs, 0);
  };
  assert.equal(sim.carried(2), undefined);
  assert.deepEqual(sim.carried(1), { slots: 8, holds: 10, pickaxe: undefined, stacks: [] });
  give('dig', x + 1, y + 1);
  give('dig', x + 1, y + 2);
  const { slots, stacks } = sim.carried(1)!;
  assert.equal(slots, 8);
  assert.deepEqual(stacks, [{ material: 'earth', count: 2 }]);
  give('place', x + 1, y + 1, 'earth');
  assert.deepEqual(sim.carried(1)!.stacks, [{ material: 'earth', count: 1 }]);
  const { at } = sim.person(1)!;
  assert.deepEqual(sim.chest(), []);
  give('unload', at.x, at.y);
  // With what they dug on the way back up
  const { holding } = readCrowd(sim.crowd(-1, -1, 3, 3)).chest!;
  assert.ok(holding >= 1);
  assert.deepEqual(sim.chest(), [{ material: 'earth', count: holding }]);
  assert.deepEqual(sim.carried(1), { slots: 8, holds: 10, pickaxe: undefined, stacks: [] });
  sim.free();
});

test('someone can be given ladders, as many as fill a slot', async () => {
  const sim = (await core()).start(1n);
  assert.ok(sim.order({ tick: 1, person: 1, kind: 'give', x: 0, y: 0, material: 'ladder' }));
  sim.tick();
  assert.deepEqual(sim.carried(1)!.stacks, [{ material: 'ladder', count: 10 }]);
  sim.free();
});

test('a run is written the way the lab reads it', () => {
  const orders = [{ tick: 3, person: 1, kind: 'walk', x: -4, y: 22 }, { tick: 9, person: 1, kind: 'stop', x: 0, y: 0 }] as const;
  assert.equal(labLine(1n, 20, orders), 'npm run lab -- run 1 20 3:1:walk:-4:22 9:1:stop:0:0');
  assert.equal(labLine(1n, 20, [{ ...orders[0], material: 'coal' }]), 'npm run lab -- run 1 20 3:1:walk:-4:22:coal');
  assert.equal(labLine(1n, 20, [{ ...orders[0], kind: 'clear', size: { wide: 8, tall: 3 } }]), 'npm run lab -- run 1 20 3:1:clear:-4:22:8:3');
  // A long one is a file, with an order to a line
  const long = labLine(1n, 20, Array.from({ length: 1000 }, () => orders[0])).split('\n');
  assert.equal(long[0], 'npm run lab -- run 1 20 - << END');
  assert.deepEqual(long.slice(1, 1001), Array(1000).fill('3:1:walk:-4:22'));
  assert.deepEqual(long.slice(1001), ['END', '']);
});

test('the kinds of order, what each takes, the tiles, the jobs and what someone can be doing are the same here as in the C++', async () => {
  const { instance } = await WebAssembly.instantiate(read('../build/wasm/core.wasm'), { env: { emscripten_notify_memory_growth () {} } });
  const core = instance.exports as unknown as { memory: WebAssembly.Memory, _initialize? (): void, sim_definitions (): number };
  core._initialize?.();
  const start = core.sim_definitions();
  const bytes = new Uint8Array(core.memory.buffer);
  const theirs = new TextDecoder().decode(bytes.subarray(start, bytes.indexOf(0, start))).split('\n');
  const ours = [...Object.entries(ORDERS).map(([kind, takes]) => [kind, ...takes].join(' ')), ['tiles', ...TILES].join(' '), ['things', ...Object.entries(THINGS).map(([what, { wide, tall }]) => `${what}:${wide}x${tall}`)].join(' '), ['jobs', ...JOBS].join(' '), ['doing', ...DOING].join(' '), ['refusals', ...REFUSALS].join(' '), ['roles', ...ROLES].join(' '), ['tools', ...TOOLS].join(' '), ['recipes', ...RECIPES].join(' '), ['needs', ...Object.entries(NEEDS).map(([need, { job, ways }]) => [need, job, ...ways].join(':'))].join(' ')];
  assert.deepEqual(ours, theirs, 'ORDERS, REFUSALS, ROLES, TILES, THINGS, JOBS and DOING in src/core.ts have to match core/src/orders.hpp, tiles.hpp and sim.hpp, and TOOLS, RECIPES and NEEDS tools.hpp, recipes.hpp and needs.hpp');
});

test('a damaged save is refused, and the next one still loads', async () => {
  const { start, load } = await core();
  const sim = start(1n);
  sim.tick(10);
  const save = sim.save();
  for (const at of [0, 4, 8, 20, save.length - 1]) {
    const damaged = save.slice();
    damaged[at] ^= 1;
    assert.equal(load(damaged), undefined);
  }
  assert.equal(load(new Uint8Array()), undefined);
  assert.equal(load(save.subarray(0, -1)), undefined);
  assert.equal(load(save)!.hash(), sim.hash());
});

test('someone tired is seen to go to bed, and to be rested after', async () => {
  const sim = (await core()).start(1n);
  const { x, y } = sim.person(1)!.at;
  sim.order({ tick: 1, person: 1, kind: 'give', x: 0, y: 0, material: 'bed' });
  sim.order({ tick: 1, person: 1, kind: 'place', x: x + 5, y: y - 1, material: 'bed' });
  while (sim.person(1)!.doing !== 'sleeping' && sim.now() < 20_000) sim.tick();
  const { tiredness } = sim.person(1)!.needs;
  assert.ok(tiredness >= 50 && tiredness < 100, String(tiredness)); // with nothing to do, they don't put it off
  assert.deepEqual(sim.plan(1)!.jobs, [{ kind: 'sleep', x: x + 5, y: y - 1, way: 'bed' }]);
  while (sim.person(1)!.jobs > 0 && sim.now() < 30_000) sim.tick();
  assert.equal(sim.person(1)!.needs.tiredness, 12); // as it isn't in a house
  sim.free();
});

test('a builder is seen to make a bed for everyone', async () => {
  const sim = (await core()).start(1n);
  assert.deepEqual(sim.society(), { people: 1, beds: 0, bedsComing: 0 });
  assert.equal(sim.preview({ tick: 1, person: 1, kind: 'role', x: 0, y: 0, role: 'builder' }).refused, undefined);
  sim.order({ tick: 1, person: 1, kind: 'role', x: 0, y: 0, role: 'builder' });
  sim.tick(40);
  assert.equal(sim.person(1)!.role, 'builder');
  const plans = (goal: string) => sim.plan(1)!.jobs.some(({ kind }) => kind === goal);
  assert.ok(plans('level')); // the ground first, and then the floor on it, which has no bed
  assert.deepEqual(sim.society(), { people: 1, beds: 0, bedsComing: 0 });
  while (!plans('home') && sim.now() < 10_000) sim.tick();
  assert.deepEqual(sim.society(), { people: 1, beds: 0, bedsComing: 1 });
  while (sim.person(1)!.jobs > 0 && sim.now() < 20_000) sim.tick();
  assert.deepEqual(sim.society(), { people: 1, beds: 1, bedsComing: 0 });
  sim.free();
});

test('someone hungry is seen to eat', async () => {
  const sim = (await core()).start(1n);
  while (sim.person(1)!.doing !== 'eating' && sim.now() < 20_000) sim.tick();
  assert.ok(sim.person(1)!.needs.hunger >= 100);
  const [{ kind, way }] = sim.plan(1)!.jobs;
  assert.equal(kind, 'eat');
  assert.equal(way, 'fruit');
  while (sim.person(1)!.doing === 'eating') sim.tick();
  assert.equal(sim.person(1)!.needs.hunger, 66);
  sim.free();
});

test('the food there is can be seen, and how long it will do, until everyone has starved', async () => {
  const sim = (await core()).start(1n);
  const start = sim.food();
  assert.deepEqual([start.people, start.dead, start.stored, start.carried], [1, 0, 0, 0]);
  assert.ok(start.lying > 0);
  sim.order({ tick: 1, person: 1, kind: 'give', x: 0, y: 0, material: 'fruit' });
  sim.tick();
  assert.equal(sim.food().carried, 10);
  assert.ok(sim.food().lasts! > start.lasts!);

  // Far down, with nothing to eat and no time to dig their way up
  let y = 1500;
  while (TILES[sim.look(0, y >> 5).front[(y & 31) * CHUNK]] !== 'air') y++;
  assert.ok(sim.order({ tick: 2, person: 0, kind: 'join', x: 0, y }));
  sim.tick(20_000);
  const { doing, jobs } = sim.person(2)!;
  assert.deepEqual([doing, jobs], ['dead', 0]);
  assert.deepEqual([sim.food().people, sim.food().dead], [1, 1]);
  assert.equal(sim.person(1)!.doing === 'dead', false);
  assert.equal(sim.preview({ tick: sim.now() + 1, person: 2, kind: 'stop', x: 0, y: 0 }).refused, 'person');
  sim.free();
});

test('fruit on the ground can be seen and picked up, and nobody can be given a sapling', async () => {
  const sim = (await core()).start(1n);
  const { x, y } = sim.person(1)!.at;
  const chunks = [-1, 0, 1].flatMap(down => [-1, 0, 1].map(across => [Math.floor(x / CHUNK) + across, Math.floor(y / CHUNK) + down] as const));
  const seen = () => chunks.flatMap(place => sim.piles(...place));
  const near = seen().reduce((a, b) => Math.abs(a.x - x) <= Math.abs(b.x - x) ? a : b);
  assert.deepEqual([near.what, near.count], ['fruit', 2]);
  const { front } = sim.look(Math.floor(near.x / CHUNK), Math.floor(near.y / CHUNK));
  assert.equal(TILES[front[(near.y & 31) * CHUNK + (near.x & 31)]], 'air'); // as it isn't a tile
  assert.ok(sim.order({ tick: 1, person: 1, kind: 'pick', x: near.x, y: near.y }));
  sim.tick(200);
  assert.deepEqual(sim.carried(1)!.stacks, [{ material: 'fruit', count: 2 }]);
  assert.ok(!seen().some(pile => pile.x === near.x && pile.y === near.y));
  assert.equal(sim.preview({ tick: sim.now() + 1, person: 1, kind: 'give', x: 0, y: 0, material: 'sapling' }).refused, 'material');
  for (const material of CARRIED) assert.ok(sim.order({ tick: sim.now() + 1, person: 1, kind: 'give', x: 0, y: 0, material }), material);
  sim.free();
});

test('a room can be built and seen from TypeScript', async () => {
  const sim = (await core()).start(1n);
  const order = { tick: 1, person: 1, kind: 'build', x: 12, y: 21, material: 'planks', size: { wide: 5, tall: 2 } } as const;
  assert.equal(sim.roomAt(12, 21), undefined);
  const { refused, door } = sim.preview(order);
  assert.equal(refused, undefined);
  assert.equal(sim.preview({ ...order, size: { wide: 65, tall: 2 } }).refused, 'large');
  assert.equal(sim.preview({ ...order, x: -2 }).refused, 'chest');
  assert.equal(sim.preview({ tick: 1, person: 1, kind: 'dig', x: 12, y: 21 }).door, undefined);
  assert.equal(sim.preview(order).hatch, undefined);
  assert.deepEqual(sim.preview({ ...order, kind: 'house', y: 18, size: { wide: 5, tall: 5 } }).hatch, { x: door!.x < 12 ? 16 : 12, y: 20 });
  assert.ok(sim.order(order));
  sim.tick(1);
  assert.deepEqual(sim.plan(1)!.jobs.slice(-1), [{ kind: 'build', x: 12, y: 21, material: 'planks', size: order.size }]);
  while (sim.person(1)!.jobs > 0 && sim.now() < 5000) sim.tick();
  const room = sim.roomAt(14, 22);
  assert.equal(room?.tiles.length, 10);
  assert.deepEqual([room.doors, room.hatches, room.beds, room.torches], [1, 0, 0, 0]);
  assert.ok(sim.things(Math.floor(door!.x / CHUNK), Math.floor(door!.y / CHUNK)).some(({ what, x, y }) => what === 'door' && x === door!.x && y === door!.y));
  assert.ok(room.tiles.some(({ x, y }) => x === 12 && y === 21));
  assert.equal(sim.plan(1)!.gaveUp, undefined);

  sim.order({ ...order, tick: sim.now() + 1, kind: 'home', y: 17, material: 'stone' }); // which they wait for others to bring
  sim.tick(5000);
  const [{ kind, material }] = sim.plan(1)!.jobs;
  assert.deepEqual([kind, material, sim.person(1)!.doing], ['fetch', 'stone', 'nothing']);

  const started = sim.now() + 1;
  sim.order({ tick: started, person: 1, kind: 'stop', x: 0, y: 0 });
  sim.order({ ...order, tick: started, y: -60 }); // in the air, with nothing to hold on to
  sim.tick(2);
  const { tick, ...why } = sim.plan(1)!.gaveUp!;
  assert.ok(tick >= started && tick <= sim.now());
  assert.deepEqual([why.goal, why.x, why.y, why.lacks], ['build', 12, -60, undefined]);
  sim.free();
});
