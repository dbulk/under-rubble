import assert from 'node:assert/strict';
import { test } from 'node:test';
import { HEAL, HEALTH, SAFE, wakingSpot } from '../src/falls.ts';
import { Game, type GameEvent } from '../src/game.ts';
import { AIR, EARTH, GRANITE, LADDER, PLANKS } from '../src/tiles.ts';
import { World } from '../src/world.ts';

const KEY: Readonly<Record<string, number>> = { '#': EARTH, H: LADDER };

/** A world drawn in text: # is earth, H is a ladder, @ is the digger */
function draw (...rows: string[]): Game {
  const text = rows.join('');
  const width = rows[0].length;
  const world = new World(width, rows.length, Uint8Array.from(text, (tile) => KEY[tile] ?? AIR));
  const start = text.indexOf('@');
  return new Game(world, { x: start % width, y: Math.floor(start / width) });
}

function run (game: Game, seconds = 5): GameEvent[] {
  const events: GameEvent[] = [];
  for (let left = seconds; left > 0; left -= 1 / 60) {
    events.push(...game.step(1 / 60));
  }
  return events;
}

/** A ledge with a drop of this many tiles beside it. The middle column, where the digger wakes, is the ledge's edge. */
const ledge = (depth: number): Game => draw(' @ ', ...Array.from({ length: depth }, () => '## '), '###');

/** How much health stepping off the ledge takes, before any comes back */
function fall (game: Game): number {
  game.nudge(1, 0);
  run(game, 2);
  return HEALTH - game.health;
}

test('a short fall is harmless, and a long one hurts more the longer it is', () => {
  for (const [depth, harm] of [[1, 0], [SAFE, 0], [SAFE + 1, 1], [SAFE + 2, 2], [SAFE + 6, 6]]) {
    const game = ledge(depth);
    assert.equal(fall(game), harm, `${depth} tiles`);
    assert.deepEqual([game.x, game.y], [2, depth]);
  }
});

test('a ladder caught or deep water ends the count', () => {
  const ladder = ledge(12);
  ladder.world.set(2, 4, LADDER);
  assert.equal(fall(ladder), 0);
  assert.deepEqual([ladder.x, ladder.y], [2, 3]); // standing on top of it
  const water = ledge(12);
  water.world.water.pour(2, 12, 240);
  assert.equal(fall(water), 0);
  assert.equal(water.y, 12);
  const puddle = ledge(12);
  puddle.world.water.pour(2, 12, 40);
  assert.equal(fall(puddle), 8);
});

test('health comes back with the clock, however long the steps are', () => {
  for (const dt of [1 / 60, 1, HEAL * 2.5]) {
    const game = draw('@', '#');
    assert.deepEqual(game.hurt(5), ['hurt']);
    for (let time = 0; time < HEAL * 3 - 1e-6; time += dt) {
      game.step(Math.min(dt, HEAL * 3 - time));
    }
    game.step(0.01);
    assert.equal(game.health, HEALTH - 2, `steps of ${dt}`);
    game.step(HEAL * 100);
    assert.equal(game.health, HEALTH);
  }
});

test('with none left the digger wakes at the surface with everything, and does not go back to fall again', () => {
  const game = ledge(SAFE + HEALTH);
  Object.assign(game.carried, { earth: 3, ironPick: 1 });
  const carried = { ...game.carried };
  game.tap(2, SAFE + HEALTH); // walks off after it
  game.tap(0, SAFE + HEALTH + 1);
  const events = run(game, 60);
  assert.deepEqual(events, ['hurt', 'woke']);
  assert.deepEqual([game.x, game.y, game.health, game.fallen], [1, 0, HEALTH, 0]);
  assert.deepEqual(game.carried, carried);
  assert.deepEqual([game.jobs, game.work], [[], undefined]);
});

test('the digger wakes on what was built where it started, or beside what was dug there, and never inside anything', () => {
  const game = draw('     ', '     ', '     ', '@    ', '#####', '#####');
  const { world } = game;
  assert.deepEqual(wakingSpot(world), { x: 2, y: 3 });
  world.build(2, 3, PLANKS);
  world.build(2, 2, PLANKS);
  assert.deepEqual(wakingSpot(world), { x: 2, y: 1 });
  world.set(2, 2, AIR);
  world.set(2, 3, AIR);
  world.set(2, 4, AIR);
  assert.deepEqual(wakingSpot(world), { x: 1, y: 3 });
  game.hurt(HEALTH);
  assert.deepEqual([game.x, game.y], [1, 3]);
});

test('waking with the relic does not win until it is carried up again from where the fall was', () => {
  // The surface, then a ledge over a drop underground, with a ladder back up
  const bottom = SAFE + HEALTH + 2;
  let game = draw('    ', '###H', ' @ H', ...Array.from({ length: bottom - 3 }, () => '## H'), '## H', '####');
  game.world.ground.fill(1);
  game.carried.relic = 1;
  game.nudge(1, 0);
  assert.ok(run(game).includes('woke'));
  assert.deepEqual([game.x, game.y, game.carried.relic, game.relicRow, game.won], [2, 0, 1, bottom, false]);
  game.nudge(1, 0); // a little way down and up isn't enough
  run(game);
  game.nudge(0, 1);
  run(game);
  assert.deepEqual([game.x, game.y], [3, 1]);
  game.tap(2, 0);
  assert.deepEqual(run(game), []);
  game = Game.restore(structuredClone(game.save())) as Game;
  assert.equal(game.relicRow, bottom);
  game.tap(2, bottom);
  run(game);
  assert.deepEqual([game.y, game.relicRow, game.won], [bottom, 0, false]);
  game.tap(2, 0);
  assert.deepEqual(run(game), ['won']);
});

/** A pit straight down from the start, and a ladder a longer way around to the bottom of it */
const pit = (ladder: string): Game => draw('  @        ', ...Array.from({ length: 7 }, () => `# ########${ladder}`), `#         ${ladder}`, '###########');

test('walking goes around a fall that hurts when there is a way, and takes it when there is none', () => {
  const around = pit('H');
  around.tap(1, 8);
  run(around, 10);
  assert.deepEqual([around.x, around.y, around.health], [1, 8, HEALTH]);
  const down = pit('#');
  down.tap(1, 8);
  assert.ok(run(down, 2).includes('hurt'));
  assert.deepEqual([down.x, down.y, down.jobs], [1, 8, []]);
});

/** Earth over a tall cave that reaches this far across, with more earth under it */
const cavern = (across: number): Game => draw('@       ', '########',
  ...Array.from({ length: 8 }, () => ' '.repeat(across).padEnd(8, '#')), '########', '########', '########');

test('digging goes around a cave that would hurt to fall into, and drops in when there is no other way', () => {
  const around = cavern(4);
  around.tap(1, 11);
  assert.deepEqual(run(around, 60).filter((event) => event !== 'dug'), []);
  assert.deepEqual([around.jobs, around.world.get(1, 11), around.health], [[], AIR, HEALTH]);
  const through = cavern(8);
  through.tap(1, 11);
  assert.ok(run(through, 8).includes('hurt'));
  run(through, 60);
  assert.deepEqual([through.jobs, through.world.get(1, 11)], [[], AIR]);
});

test('a floor over a cave is dug from beside it, unless there is nowhere else to stand', () => {
  for (const order of [(game: Game) => { game.tap(1, 1); }, (game: Game) => { game.nudge(0, 1); }]) {
    const game = draw(' @ ', '###', ...Array.from({ length: 8 }, () => '   '), '###');
    order(game);
    run(game);
    assert.deepEqual([game.jobs, game.world.get(1, 1), game.y, game.health], [[], AIR, 0, HEALTH]);
  }
  const only = draw('@', '#', ...Array.from({ length: 8 }, () => ' '), '#');
  only.tap(0, 1);
  assert.ok(run(only, 2).includes('hurt'));
});

/** A new game with a drop dug under the start, which the digger steps into */
function shaft (depth: number): Game {
  const game = Game.create(4);
  const { world, x, y } = game;
  for (let down = 1; down <= depth; down++) {
    world.set(x, y + down, AIR);
  }
  world.set(x, y + depth + 1, EARTH);
  return game;
}

test('a reload in mid-fall does not shorten the fall, and the same play gives the same game', () => {
  const play = (reload: boolean): Game => {
    let game = shaft(SAFE + 4);
    run(game, 0.3);
    assert.ok(game.fallen > 1 && game.fallen < SAFE + 4);
    if (reload) {
      game = Game.restore(structuredClone(game.save())) as Game;
    }
    run(game, 1);
    assert.equal(game.health, HEALTH - 4);
    run(game, 3);
    return game;
  };
  assert.deepEqual(play(false).save(), play(false).save());
  assert.deepEqual(play(true).save(), play(false).save());
});

test('an older save starts at full health, even one made in mid-fall, and health that makes no sense is refused', () => {
  const falling = shaft(SAFE + 4);
  run(falling, 0.3);
  const { health, fallen, relicRow, ...old } = falling.save();
  assert.deepEqual([health, relicRow], [HEALTH, 0]);
  assert.ok((fallen ?? 0) > 0);
  const restored = Game.restore(structuredClone(old)) as Game;
  assert.deepEqual([restored.health, restored.fallen, restored.relicRow], [HEALTH, 0, 0]);
  run(restored);
  assert.equal(restored.world.stands(restored.x, restored.y), true);
  const hurt = falling.save();
  assert.equal(Game.restore({ ...hurt, health: 3 })?.health, 3);
  for (const bad of [{ health: 0 }, { health: HEALTH + 1 }, { health: 2.5 }, { health: '3' }, { fallen: -1 }, { fallen: NaN }, { relicRow: -1 }, { relicRow: hurt.height }]) {
    assert.equal(Game.restore({ ...hurt, ...bad }), undefined, JSON.stringify(bad));
  }
});

/** Ore beside the bottom of an open shaft, with rock or something built all around the rest of it */
function shaftWithOre (walls: 'none' | 'built' | 'hard'): Game {
  const depth = SAFE + 4;
  const game = draw('@     ', '## ###', ...Array.from({ length: depth - 1 }, () => '## ###'), '######', '######');
  const { world } = game;
  if (walls !== 'none') {
    for (let y = 1; y < world.height; y++) {
      for (let x = 0; x < world.width; x++) {
        if (world.solid(x, y) && !(x === 3 && y === depth)) {
          if (walls === 'built') {
            world.build(x, y, PLANKS);
          } else {
            world.set(x, y, GRANITE);
          }
        }
      }
    }
  }
  return game;
}

test('ore at the bottom of an open shaft is reached by digging, not by jumping', () => {
  const game = shaftWithOre('none');
  game.tap(3, SAFE + 4);
  const events = run(game, 60);
  assert.ok(!events.includes('hurt'));
  assert.deepEqual([game.jobs, game.world.get(3, SAFE + 4), game.health], [[], AIR, HEALTH]);
});

test('with no way to dig to it, the fall down the shaft is taken', () => {
  for (const walls of ['built', 'hard'] as const) {
    const game = shaftWithOre(walls);
    game.tap(3, SAFE + 4);
    const events = run(game, 60);
    assert.deepEqual(events, ['hurt', 'dug'], walls);
    assert.deepEqual([game.jobs, game.world.get(3, SAFE + 4)], [[], AIR], walls);
  }
});
