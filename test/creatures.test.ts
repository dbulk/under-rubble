import assert from 'node:assert/strict';
import { test } from 'node:test';
import { CREATURES, MOST, PAUSE, SHY, type Creature } from '../src/creatures.ts';
import { HEALTH } from '../src/falls.ts';
import { Game, type GameEvent } from '../src/game.ts';
import { AIR, EARTH, LADDER, STONE, TORCH } from '../src/tiles.ts';
import { World } from '../src/world.ts';

const KEY: Readonly<Record<string, number>> = { '#': EARTH, H: LADDER, t: TORCH };
const HARM = CREATURES.lurker.harm;

/** An underground world drawn in text, with no way to the sky: # is earth, H is a ladder, t is a torch, @ is the digger and each c a creature */
function draw (...rows: string[]): Game {
  const text = rows.join('');
  const width = rows[0].length;
  const world = new World(width, rows.length, Uint8Array.from(text, (tile) => KEY[tile] ?? AIR), new Uint8Array(width));
  const start = text.indexOf('@');
  const game = new Game(world, { x: start % width, y: Math.floor(start / width) });
  [...text].forEach((tile, place) => {
    if (tile === 'c') {
      game.creatures.add('lurker', { x: place % width, y: Math.floor(place / width) });
    }
  });
  return game;
}

function run (game: Game, seconds: number, each: () => void = () => {}): GameEvent[] {
  const events: GameEvent[] = [];
  for (let left = seconds; left > 0; left -= 1 / 60) {
    events.push(...game.step(1 / 60));
    each();
  }
  return events;
}

const cave = (row: string): Game => draw('#'.repeat(row.length), row, '#'.repeat(row.length));
const count = (events: GameEvent[], wanted: GameEvent): number => events.filter((event) => event === wanted).length;
const lit = (game: Game, { walker }: Creature): boolean => game.light.get(walker.x, walker.y) >= SHY;

test('one comes through the dark, is heard first, and hurts by touch with a pause between', () => {
  const game = cave('#@        c#');
  const events = run(game, 1);
  assert.deepEqual(events, ['stirs']);
  events.push(...run(game, 2));
  assert.equal(game.health, HEALTH - HARM);
  assert.deepEqual(events.slice(0, 2), ['stirs', 'bitten']);
  assert.equal(count(events, 'stirs'), 1);
  const [creature] = game.creatures.list;
  assert.equal(creature.walker.x, 2);
  const more = count(run(game, 3 * PAUSE + 0.1), 'bitten');
  assert.equal(more, 3);
});

test('two at once take no more than one', () => {
  const game = cave('#c@c#');
  assert.equal(count(run(game, PAUSE - 0.1), 'bitten'), 1);
  assert.equal(game.health, HEALTH - HARM);
});

test('it never goes into the light, however near the digger is', () => {
  const game = cave('#@    t                    c      #');
  run(game, 120, () => { assert.equal(lit(game, game.creatures.list[0]), false); });
  assert.equal(game.health, HEALTH);
});

test('a torch put beside one does away with the danger at once, and it leaves for the dark', () => {
  const game = cave(`#@c${' '.repeat(30)}#`);
  assert.deepEqual(run(game, 0.1), ['stirs', 'bitten']);
  game.world.build(game.x, game.y, TORCH);
  const [creature] = game.creatures.list;
  assert.equal(lit(game, creature), true);
  assert.equal(count(run(game, 10), 'bitten'), 0);
  assert.equal(lit(game, creature), false);
  assert.deepEqual(game.creatures.list, [creature]);
});

test('one with nowhere dark to go is gone, and so is one that daylight is let in to', () => {
  const shut = cave('#@  c#');
  shut.world.build(3, 1, TORCH);
  run(shut, 2);
  assert.deepEqual(shut.creatures.list, []);
  const open = draw('       ', ...Array.from({ length: 5 }, () => '#######'), '#@   c#', '#######');
  open.world.ground.fill(1);
  assert.equal(lit(open, open.creatures.list[0]), false);
  for (let y = 1; y <= 5; y++) {
    open.world.set(5, y, AIR);
  }
  run(open, 2);
  assert.deepEqual([open.creatures.list, open.health], [[], HEALTH]);
});

test('a tap on one that is close drives it off, wherever it has got to by then, and leaves no job', () => {
  const game = cave(`#@ c${' '.repeat(20)}#`);
  const [creature] = game.creatures.list;
  game.tap(3, 1);
  assert.equal(game.driving?.creature, creature);
  assert.deepEqual(game.jobs, []);
  const events = run(game, 5);
  assert.equal(count(events, 'drove'), 1);
  assert.deepEqual([game.driving, game.jobs, count(events, 'bitten')], [undefined, [], 0]);
  assert.ok(creature.walker.x > 8, `it got to ${creature.walker.x}`);
  assert.ok(Object.values(game.carried).every((amount) => amount === 0));
  assert.equal(count(run(game, 60), 'bitten') > 0, true); // and it comes back
});

test('a tap on one far off, or behind a wall, is a tap on the tile', () => {
  const far = cave('#@     c#');
  far.tap(7, 1);
  assert.deepEqual([far.driving, far.jobs[0].kind], [undefined, 'walk']);
  const wall = cave('#@#c#');
  wall.tap(3, 1);
  assert.equal(wall.driving, undefined);
});

test('a key toward one drives it off, even in the middle of a job, which goes on after', () => {
  const game = draw('####################', '#@c                #', '####################');
  game.tap(1, 2);
  run(game, 0.05);
  game.nudge(1, 0);
  assert.notEqual(game.driving, undefined);
  const events = run(game, 3);
  assert.deepEqual([count(events, 'drove'), count(events, 'dug'), game.jobs], [1, 1, []]);
  const away = cave('# @c#');
  away.nudge(-1, 0);
  assert.equal(away.driving, undefined);
  assert.equal(away.jobs[0].kind, 'walk');
});

test('one built on is gone, and none is ever inside anything solid', () => {
  for (const seconds of [0, 0.05, 0.3, 0.5, 0.8]) {
    const game = cave('#@     c     #');
    run(game, seconds);
    const [{ walker }] = game.creatures.list;
    const { from } = walker;
    game.world.build(from.x, from.y, STONE);
    game.step(1 / 60);
    for (const { walker: { x, y, from } } of game.creatures.list) {
      assert.deepEqual([game.world.solid(x, y), game.world.solid(from.x, from.y)], [false, false]);
    }
    game.world.build(walker.x, walker.y, STONE);
    game.step(1 / 60);
    assert.deepEqual(game.creatures.list, []);
    assert.notEqual(Game.restore(game.save()), undefined);
  }
});

test('a long fall is the end of one, which it never chooses', () => {
  const rows = ['##########', '#@      c#', '######## #', ...Array.from({ length: 8 }, () => '######## #'), '##########'];
  const edge = draw(...rows.map((row, y) => y === 2 ? '##########' : row));
  run(edge, 0.1);
  edge.creatures.list[0].walker.put({ x: 8, y: 1 });
  edge.world.set(8, 2, AIR);
  run(edge, 3);
  assert.deepEqual(edge.creatures.list, []);
  const careful = draw('##############', '#@    c      #', '########## ###', ...Array.from({ length: 8 }, () => '########## ###'), '##############');
  careful.creatures.scare(careful.creatures.list[0]); // so it would like to go that way
  run(careful, 15);
  assert.deepEqual([careful.creatures.list.length, careful.creatures.list[0].walker.y], [1, 1]);
});

test('knocked out by one, the digger wakes at the surface with none about and nothing to do', () => {
  const game = draw('       ', ...Array.from({ length: 5 }, () => '#######'), '#@ c  #', '#######');
  game.world.ground.fill(1);
  game.health = 1;
  game.tap(1, 5);
  const events = run(game, 1.5);
  assert.deepEqual(events.filter((event) => event !== 'dug'), ['stirs', 'bitten', 'woke']);
  assert.deepEqual([game.y, game.health, game.jobs, game.creatures.list], [0, HEALTH, [], []]);
});

/** A new game with the digger put in the biggest cave there is, near the middle of the world */
function deep (seed: number): Game {
  const game = Game.create(seed);
  const { world } = game;
  let most = 0;
  for (let y = 50; y < 75; y++) {
    for (let x = 60; x < 200; x++) {
      const room = world.solid(x, y) || !world.solid(x, y + 1) ? 0 :
        Array.from({ length: 625 }, (_, i) => world.solid(x - 12 + i % 25, y - 12 + Math.floor(i / 25)) ? 0 : 1).reduce((sum: number, open) => sum + open, 0);
      if (room > most) {
        most = room;
        [game.x, game.y] = [x, y];
      }
    }
  }
  return game;
}

test('a few turn up in the dark, out of sight, never too many, in the light, in the open or in anything solid', () => {
  let came = 0;
  for (let seed = 0; seed < 8; seed++) {
    const game = deep(seed);
    let before: readonly Creature[] = [];
    run(game, 90, () => {
      const { list } = game.creatures;
      assert.ok(list.length <= MOST);
      for (const creature of list) {
        const { x, y } = creature.walker;
        assert.equal(game.world.solid(x, y), false);
        assert.equal(game.world.underground(x, y), true);
        assert.equal(lit(game, creature), false);
        if (!before.includes(creature)) {
          came++;
          assert.ok(Math.hypot(x - game.x, y - game.y) >= 12); // a little closer if the digger was knocked out
        }
      }
      before = list;
    });
  }
  assert.ok(came >= 8, `${came} came`);
});

test('the same game follows with and without a reload', () => {
  const play = (reloads: number[]): Game => {
    let game = deep(3);
    for (let i = 0; i < 90 * 60; i++) {
      if (reloads.includes(i)) {
        game = Game.restore(structuredClone(game.save())) as Game;
      }
      game.step(1 / 60);
    }
    return game;
  };
  const save = play([]).save();
  assert.ok((save.creatures?.list.length ?? 0) > 0);
  assert.deepEqual(play([]).save(), save);
  assert.deepEqual(play([600, 1234, 2001, 2017, 3000, 5000]).save(), save);
});

test('a save from before there were any starts with none, gets some, and is the same each time', () => {
  const load = (): Game => {
    const { creatures, ...old } = deep(3).save();
    assert.notEqual(creatures, undefined);
    const game = Game.restore(structuredClone(old)) as Game;
    assert.deepEqual(game.creatures.list, []);
    run(game, 60);
    return game;
  };
  assert.ok(load().creatures.list.length > 0);
  assert.deepEqual(load().save(), load().save());
});

test('creatures that make no sense are left out or put right, and the rest of the save is kept', () => {
  const game = cave('#@     c#');
  run(game, 0.5);
  const save = game.save();
  const { creatures } = save;
  assert.ok(creatures !== undefined && creatures.list[0].walk.seconds > 0);
  assert.deepEqual(Game.restore(structuredClone(save))?.save(), save);
  const [one] = creatures.list;
  const load = (bad: unknown): NonNullable<typeof creatures> => {
    const restored = Game.restore({ ...save, creatures: bad }) as Game;
    const mended = restored.save();
    assert.deepEqual({ ...mended, creatures }, save, JSON.stringify(bad));
    assert.deepEqual(Game.restore(structuredClone(mended))?.save(), mended, JSON.stringify(bad));
    run(restored, 5);
    return mended.creatures as NonNullable<typeof creatures>;
  };
  const walking = (bad: object): object => ({ ...one, walk: { ...one.walk, ...bad } });
  const lists = [
    null, 'c', [null], [{}], [{ ...one, kind: 'toString' }], [{ ...one, walk: undefined }],
    ...[{ x: 0 }, { x: 1.5 }, { y: 99 }, { from: undefined }, { from: { x: 2, y: 1 } }].map((bad) => [walking(bad)])
  ];
  for (const bad of [null, 3, ...lists.map((list) => ({ ...creatures, list }))]) {
    assert.deepEqual(load(bad).list, [], JSON.stringify(bad));
  }
  assert.equal(load({ ...creatures, list: Array.from({ length: MOST + 1 }, () => one) }).list.length, MOST);
  const mend = (bad: object): typeof one => load({ ...creatures, list: [bad] }).list[0];
  assert.equal(mend({ ...one, wait: NaN }).wait, 0);
  assert.equal(mend({ ...one, scared: -1 }).scared, 0);
  assert.equal(mend({ ...one, hunting: 1 }).hunting, false);
  assert.equal(mend(walking({ fallen: -1 })).walk.fallen, 0);
  assert.equal(mend(walking({ seconds: NaN })).walk.seconds, 0);
  assert.equal(mend(walking({ elapsed: 9 })).walk.elapsed, one.walk.seconds);
  assert.equal(load({ ...creatures, pause: -1 }).pause, 0);
  assert.ok(Number.isInteger(load({ ...creatures, random: 0.5 }).random));
});
