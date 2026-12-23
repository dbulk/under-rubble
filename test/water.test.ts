import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { test } from 'node:test';
import { Game } from '../src/game.ts';
import { seeded } from '../src/random.ts';
import { AIR, EARTH, GRANITE, LADDER, PLANKS, TORCH, TRUNK } from '../src/tiles.ts';
import { sprout } from '../src/trees.ts';
import { FLOWS, FULL } from '../src/water.ts';
import { World, generate } from '../src/world.ts';

const KEY: Readonly<Record<string, number>> = { '#': EARTH, H: LADDER, t: TORCH, g: GRANITE, p: PLANKS };

/** A world drawn in text: ~ is a tile full of water, # is earth, H is a ladder, @ is the digger */
function draw (...rows: string[]): Game {
  const text = rows.join('');
  const width = rows[0].length;
  const world = new World(width, rows.length, Uint8Array.from(text, (tile) => KEY[tile] ?? AIR));
  [...text].forEach((tile, place) => {
    if (tile === '~') {
      world.water.pour(place % width, Math.floor(place / width), FULL);
    }
  });
  const start = text.indexOf('@');
  return new Game(world, { x: start % width, y: Math.floor(start / width) });
}

function run (game: Game, seconds = 10): void {
  for (let left = seconds; left > 0; left -= 1 / 60) {
    game.step(1 / 60);
  }
}

const amount = ({ world }: Game): number => world.water.levels.reduce((sum, level) => sum + level, 0);

/** Runs until the water is at rest, checking that none is made or lost */
function settle (game: Game, seconds = 300): void {
  const before = amount(game);
  for (let left = seconds * FLOWS; left > 0 && !game.world.water.still; left--) {
    game.step(1 / FLOWS);
    assert.equal(amount(game), before);
  }
  assert.equal(game.world.water.still, true);
}

/** A big pool over a deep shaft, with a plug between them, and side rooms at the bottom */
function reservoir (): Game {
  const world = new World(40, 60, new Uint8Array(40 * 60).fill(EARTH));
  for (let y = 5; y < 15; y++) {
    for (let x = 5; x < 35; x++) {
      world.set(x, y, AIR);
      world.water.pour(x, y, FULL);
    }
  }
  for (let y = 16; y < 58; y++) {
    world.set(20, y, AIR);
  }
  for (let x = 3; x < 37; x++) {
    world.set(x, 50, AIR);
    world.set(x, 57, AIR);
  }
  world.set(2, 2, AIR);
  return new Game(world, { x: 2, y: 2 });
}

test('a pool dug into from below falls and spreads', () => {
  const game = draw('#~~~#', '##~##', '#####', '#@  #', '#####');
  settle(game);
  game.tap(2, 2);
  run(game, 3);
  settle(game);
  const { water } = game.world;
  assert.equal(game.world.get(2, 2), AIR);
  assert.equal(amount(game), 4 * FULL);
  assert.equal(water.get(2, 1), 0);
  for (const x of [1, 2, 3]) {
    assert.ok(water.get(x, 3) > FULL * 0.9, `${water.get(x, 3)} at ${x}`);
  }
  assert.equal(game.jobs.length, 0);
});

test('a big pool empties down a shaft with none made or lost, comes to rest, and then does nothing', () => {
  const game = reservoir();
  settle(game);
  game.world.set(20, 15, AIR);
  const { changes } = game.world;
  settle(game);
  assert.equal(game.world.changes, changes);
  const { water } = game.world;
  assert.ok(water.get(3, 57) > FULL * 0.9, 'the far end of the lowest room fills'); // a tile can be 1 lower than the next
  const levels = water.levels.slice();
  assert.ok(levels.every((level, place) => level === 0 || !game.world.solid(place % 40, Math.floor(place / 40))));
  water.levels[2 * 40 + 2] = FULL; // behind its back, so only looking at every tile would find it
  water.levels[7 * 40 + 6] = 100;
  const after = water.levels.slice();
  run(game, 5);
  assert.deepEqual(water.levels, after);
});

test('water at rest is close to level, and what is spread thin stops', () => {
  const pool = draw('#~~~~        #', '##############', '@             ', '##############');
  settle(pool);
  const levels = Array.from({ length: 12 }, (_, i) => pool.world.water.get(i + 1, 0));
  levels.forEach((level, i) => { assert.ok(i === 0 || Math.abs(level - levels[i - 1]) <= 1, String(levels)); });
  const thin = draw(`@~${' '.repeat(40)}`, '#'.repeat(42));
  settle(thin);
  const wet = thin.world.water.levels.filter((level) => level > 0);
  assert.ok(wet.length < 15 && Math.min(...wet) >= FULL / 10, String(wet));
});

test('what is moving goes on after a reload just as it would have', () => {
  const play = (reloads: number[]): Game => {
    let game = reservoir();
    game.world.set(20, 15, AIR);
    for (let i = 0; i < 40 * FLOWS; i++) {
      if (reloads.includes(i)) {
        assert.equal(game.world.water.still, false);
        game = Game.restore(structuredClone(game.save())) as Game;
      }
      game.step(1 / FLOWS);
    }
    return game;
  };
  const save = play([]).save();
  assert.deepEqual(play([]).save(), save);
  assert.deepEqual(play([1, 7, 100, 101, 350]).save(), save);
});

test('it moves at the same speed however long the steps are', () => {
  const levels = [1 / 240, 1 / 60, 0.27].map((dt) => {
    const game = reservoir();
    game.world.set(20, 15, AIR);
    for (let i = Math.round(5.4 / dt) + 1; i > 0; i--) {
      game.step(i === 1 ? 0.02 : dt);
    }
    assert.equal(game.world.water.still, false);
    return game.world.water.levels;
  });
  assert.deepEqual(levels[1], levels[0]);
  assert.deepEqual(levels[2], levels[0]);
});

test('a wall built in water holds it back', () => {
  const game = draw('       ', '@      ', '##~~~~#', '#######');
  settle(game);
  game.carried.stone = 1;
  game.holding = 'stone';
  game.tap(3, 2);
  run(game);
  settle(game);
  const { world } = game;
  assert.equal(world.solid(3, 2), true);
  assert.equal(world.water.get(3, 2), 0);
  const right = [4, 5].map((x) => world.water.get(x, 2));
  world.set(1, 2, AIR); // the left drains into this, and the right stays
  run(game, 5);
  assert.ok(world.water.get(1, 2) > 0 && world.water.get(2, 2) < FULL);
  assert.deepEqual([4, 5].map((x) => world.water.get(x, 2)), right);
});

test('building on water pushes it into the tiles around, and only what has no room is lost', () => {
  const open = draw('@   ', '#~ #', '####');
  open.world.build(1, 1, EARTH);
  assert.equal(amount(open), FULL);
  settle(open);
  const shut = draw('@###', '#~##', '####');
  shut.world.build(1, 1, EARTH);
  assert.equal(amount(shut), 0);
  assert.equal(shut.world.water.still, false);
  run(shut, 1);
  assert.equal(shut.world.water.still, true);
});

test('wading is slower, but only when it is deep, and nothing stops the digger under water', () => {
  const time = (row: string, level = FULL): number => {
    const game = draw(' '.repeat(row.length), row, '#'.repeat(row.length));
    game.world.water.levels.forEach((was, place) => { game.world.water.levels[place] = was > 0 ? level : 0; });
    game.tap(row.length - 1, 1);
    let steps = 0;
    for (; game.x < row.length - 1; steps++) {
      assert.ok(steps < 1000);
      game.step(1 / 60);
    }
    return steps;
  };
  const dry = time(`@${' '.repeat(11)}`);
  assert.ok(time('@~~~~~~~~~~~') > dry * 1.6);
  assert.equal(time('@~~~~~~~~~~~', FULL / 10), dry);
  const under = draw('#~~~#', '#~~~#', '#@~g#', '#####');
  under.carried.ironPick = 1;
  under.tap(3, 2);
  run(under, 60);
  assert.deepEqual([under.carried.granite, under.world.get(3, 2)], [1, AIR]);
});

test('it flows through ladders and torches, which stay as they are, and a ladder is climbed out of it', () => {
  const game = draw('   #', '#H##', '#H~#', '#Ht#', '#@##');
  game.world.set(1, 4, LADDER);
  game.world.water.pour(1, 3, FULL);
  settle(game);
  assert.equal(game.world.get(2, 3), TORCH);
  assert.ok(game.world.water.get(2, 3) > 0 && game.world.water.get(1, 4) > 0);
  game.tap(0, 0);
  run(game);
  assert.deepEqual([game.x, game.y], [0, 0]);
});

test('trees do not grow in water', () => {
  for (const [level, tile] of [[0, TRUNK], [FULL / 4, AIR]]) {
    const world = new World(1, 10);
    world.set(0, 9, EARTH);
    world.water.pour(0, 8, level);
    sprout(world, seeded(1), []);
    assert.equal(world.get(0, 8), tile);
  }
});

test('pools are in every world, underground and at rest, away from where the digger starts', () => {
  for (let seed = 0; seed < 20; seed++) {
    const game = Game.create(seed);
    const { world } = game;
    const wet = [...world.water.levels.keys()].filter((place) => world.water.levels[place] > 0);
    assert.ok(wet.length > 50, `${wet.length} wet in world ${seed}`);
    assert.ok(wet.every((place) => world.underground(place % world.width, Math.floor(place / world.width))));
    assert.equal(world.water.get(game.x, game.y), 0);
    assert.equal(world.water.still, true);
    const before = world.water.levels.slice();
    world.water.load(before); // wakes it all
    world.water.flow(1);
    assert.deepEqual(world.water.levels, before, `world ${seed} moved`);
  }
});

test('water does not change the tiles a seed gives', () => {
  const hashes = [1, 2, 3, 1766448000000].map((seed) => createHash('sha256').update(generate(seeded(seed)).tiles).digest('hex').slice(0, 16));
  assert.deepEqual(hashes, ['f27cbfe54a2a7f86', 'e329bc9b78a92db0', '9f51ffd3072501a9', 'fd085fe0668d3a1b']);
});

test('a save from before there was water is dry and stays so, and levels that make no sense are put right', () => {
  const { water = new Uint8Array(), ...old } = Game.create(3).save();
  assert.ok(water.some((level) => level > 0));
  const game = Game.restore(old) as Game;
  assert.equal(amount(game), 0);
  game.tap(game.x, game.y + 1);
  run(game, 30);
  assert.equal(amount(game), 0);
  const solid = water.slice();
  solid[old.tiles.indexOf(EARTH)] = 1;
  const over = water.slice();
  over[water.indexOf(FULL)] = FULL + 1;
  for (const bad of [null, [], new Uint8Array(3), [...water]]) {
    assert.equal(amount(Game.restore({ ...old, water: bad }) as Game), 0);
  }
  for (const bad of [solid, over]) {
    assert.deepEqual(Game.restore({ ...old, water: bad })?.world.water.levels, water);
  }
  assert.deepEqual(Game.restore({ ...old, water })?.world.water.levels, water);
});
