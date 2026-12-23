import assert from 'node:assert/strict';
import { test } from 'node:test';
import { Game } from '../src/game.ts';
import { seeded } from '../src/random.ts';
import { AIR, EARTH } from '../src/tiles.ts';
import { World, generate } from '../src/world.ts';

/** A world drawn in text: # is earth, @ is the digger */
function draw (...rows: string[]): Game {
  const text = rows.join('');
  const width = rows[0].length;
  const world = new World(width, rows.length, Uint8Array.from(text, (tile) => tile === '#' ? EARTH : AIR));
  const start = text.indexOf('@');
  return new Game(world, { x: start % width, y: Math.floor(start / width) });
}

function look ({ world, x, y }: Game): string[] {
  return Array.from({ length: world.height }, (_, row) => Array.from({ length: world.width }, (_, column) =>
    column === x && row === y ? '@' : world.get(column, row) === EARTH ? '#' : ' ').join(''));
}

function run (game: Game, seconds = 10): void {
  for (let left = seconds; left > 0; left -= 1 / 60) {
    game.step(1 / 60);
  }
}

test('a seed always gives the same world, with sky, earth and caves', () => {
  const { tiles, width, height } = generate(seeded(1));
  assert.deepEqual(generate(seeded(1)).tiles, tiles);
  assert.notDeepEqual(generate(seeded(2)).tiles, tiles);
  assert.ok(tiles.subarray(0, width).every((tile) => tile === AIR));
  const deep = tiles.subarray(width * (height / 2));
  const open = deep.filter((tile) => tile === AIR).length / deep.length;
  assert.ok(open > 0.1 && open < 0.6, `${open} of it is open`);
});

test('what is dug is underground, and what is above the hills is sky', () => {
  const game = draw('@  ', '###', '###');
  game.tap(1, 1);
  run(game);
  assert.equal(game.world.get(1, 1), AIR);
  assert.equal(game.world.underground(1, 1), true);
  assert.equal(game.world.underground(1, 0), false);
});

test('it walks to earth and digs it, and falls into the hole when it stood on it', () => {
  const game = draw('@    ', '#####', '#####');
  game.tap(4, 1);
  run(game);
  assert.deepEqual(look(game), ['   @ ', '#### ', '#####']);
  assert.equal(game.earth, 1);
  game.tap(3, 1);
  run(game);
  assert.deepEqual(look(game), ['     ', '###@ ', '#####']);
});

test('jobs are done in order, and one that is out of reach waits for the others', () => {
  const game = draw('@    ', '#####', '#####', '#####');
  game.tap(2, 2);
  game.tap(2, 1);
  run(game, 0.05);
  assert.deepEqual(game.jobs.map(({ blocked }) => blocked), [true, false]);
  run(game);
  assert.deepEqual(game.jobs, []);
  assert.equal(game.world.solid(2, 2), false);
  assert.equal(game.earth, 2);
});

test('tapping a job again cancels it', () => {
  const game = draw('@  ', '###');
  game.tap(1, 1);
  run(game, 0.1);
  assert.notEqual(game.work, undefined);
  game.tap(1, 1);
  run(game);
  assert.deepEqual(look(game), ['@  ', '###']);
});

test('a gap is filled with what was dug, and walked to with nothing to fill it', () => {
  const game = draw('@    ', '#####');
  game.tap(2, 0);
  run(game);
  assert.deepEqual(look(game), ['  @  ', '#####']);
  game.tap(3, 1);
  game.tap(1, 0);
  run(game);
  assert.deepEqual(look(game), [' #@  ', '### #']);
  assert.equal(game.earth, 0);
});

test('it can build its way out of a shaft', () => {
  const game = draw('   ', '# #', '# #', '#@#');
  game.earth = 2;
  for (let i = 0; i < 2; i++) {
    game.tap(game.x, game.y);
    run(game, 1);
  }
  assert.deepEqual(look(game), ['   ', '#@#', '###', '###']);
  game.tap(2, 0);
  run(game);
  assert.deepEqual(look(game), ['  @', '# #', '###', '###']);
});

test('it can dig steps out of a shaft with nothing to build with', () => {
  const game = draw('    ', '# ##', '#@##');
  game.nudge(1, 0);
  run(game);
  game.nudge(1, 0);
  run(game);
  assert.deepEqual(look(game), ['    ', '# ##', '# @#']);
  game.tap(1, 2);
  run(game);
  assert.equal(game.world.solid(1, 2), true);
  game.nudge(-1, 0, true);
  assert.equal(game.jobs[0].kind, 'dig');
});

test('nothing outside the world can be dug', () => {
  const game = draw('@');
  game.tap(0, 1);
  game.tap(-1, 0);
  game.nudge(0, 1);
  game.nudge(-1, 0);
  assert.deepEqual(game.jobs, []);
});

test('keys climb a step, or dig it with shift', () => {
  const climbing = draw('   ', '@# ', '###');
  climbing.nudge(1, 0);
  run(climbing);
  assert.deepEqual(look(climbing), [' @ ', ' # ', '###']);
  const digging = draw('   ', '@# ', '###');
  digging.nudge(1, 0, true);
  run(digging);
  assert.deepEqual(look(digging), ['   ', '@  ', '###']);
});

test('a save has the whole game in it, and one that makes no sense is ignored', () => {
  const game = Game.create(3);
  game.tap(game.x, game.y + 1);
  run(game);
  game.tap(game.x + 2, game.y + 3);
  const save = structuredClone(game.save());
  const restored = Game.restore(save);
  assert.deepEqual(restored?.save(), save);
  assert.equal(restored?.earth, 1);
  assert.equal(restored?.jobs.length, 1);
  for (const bad of [undefined, null, {}, { ...save, version: 0 }, { ...save, width: 5 }, { ...save, x: -1 }, { ...save, ground: undefined }, { ...save, tiles: save.tiles.map(() => 99) }]) {
    assert.equal(Game.restore(bad), undefined);
  }
});
