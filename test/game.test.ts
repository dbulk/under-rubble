import assert from 'node:assert/strict';
import { test } from 'node:test';
import { Game } from '../src/game.ts';
import { seeded } from '../src/random.ts';
import { RECIPES } from '../src/recipes.ts';
import { AIR, COAL, COPPER, EARTH, GRANITE, IRON, LADDER, PLANKS, RELIC, STONE, TILES, TORCH, TRUNK } from '../src/tiles.ts';
import { World, generate } from '../src/world.ts';

const KEY = [' ', '#', 's', 'c', 'u', 'i', 'g', '|', 'p', 'H', 't', 'R']; // each tile, by its number

/** A world drawn in text: # is earth, | is a trunk, H is a ladder, @ is the digger */
function draw (...rows: string[]): Game {
  const text = rows.join('');
  const width = rows[0].length;
  const world = new World(width, rows.length, Uint8Array.from(text, (tile) => Math.max(AIR, KEY.indexOf(tile))));
  const start = text.indexOf('@');
  return new Game(world, { x: start % width, y: Math.floor(start / width) });
}

function look ({ world, x, y }: Game): string[] {
  return Array.from({ length: world.height }, (_, row) => Array.from({ length: world.width }, (_, column) =>
    column === x && row === y ? '@' : KEY[world.get(column, row)]).join(''));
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

test('every world has all the ores and wood in it, with granite at the bottom', () => {
  for (let seed = 0; seed < 20; seed++) {
    const { tiles, width, height } = generate(seeded(seed));
    const count = (kind: number): number => tiles.filter((tile) => tile === kind).length;
    for (const kind of [STONE, COAL, COPPER, IRON, TRUNK]) {
      assert.ok(count(kind) > 60, `${count(kind)} of ${kind} in world ${seed}`);
    }
    assert.ok(tiles.subarray(width * (height - 1)).every((tile) => tile === GRANITE || tile === AIR));
  }
});

test('digging gives what was there, and stone takes longer than earth', () => {
  const game = draw('@   ', '#suc');
  game.carried.woodPick = 1;
  game.tap(1, 1);
  run(game, 0.4);
  assert.equal(game.carried.stone, 0);
  run(game);
  game.tap(2, 1);
  game.tap(3, 1);
  run(game);
  assert.deepEqual([game.carried.stone, game.carried.copper, game.carried.coal], [1, 1, 1]);
});

test('a tree comes down when it is cut, or when the ground under it is dug', () => {
  const cut = draw('  | ', '  | ', '@ | ', '####');
  cut.tap(2, 1);
  cut.tap(2, 2);
  run(cut);
  assert.deepEqual(cut.jobs, []);
  assert.equal(cut.carried.wood, 3);
  const dug = draw('  | ', '@ | ', '####', '####');
  dug.tap(2, 2);
  run(dug);
  assert.deepEqual([dug.carried.wood, dug.carried.earth], [2, 1]);
  const keys = draw(' | ', '@| ', '###');
  keys.nudge(1, 0);
  run(keys);
  keys.nudge(0, -1);
  run(keys);
  assert.equal(keys.carried.wood, 2);
});

test('a bridge can be ordered all at once', () => {
  const game = draw('@    ', '#   #', '#   #');
  game.carried.stone = 3;
  game.holding = 'stone';
  for (const x of [1, 2, 3]) {
    game.tap(x, 1);
  }
  run(game);
  assert.deepEqual(look(game).slice(1), ['#sss#', '#   #']);
  assert.equal(game.carried.stone, 0);
});

test('bare hands walk to a gap instead of filling it', () => {
  const game = draw('@  ', '###');
  game.carried.earth = 5;
  game.tap(2, 0);
  run(game);
  assert.deepEqual(look(game), ['  @', '###']);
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
  assert.equal(game.carried.earth, 1);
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
  assert.equal(game.carried.earth, 2);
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
  game.holding = 'earth';
  game.tap(1, 0);
  run(game);
  assert.deepEqual(look(game), [' #@  ', '### #']);
  assert.equal(game.carried.earth, 0);
});

test('it can build its way out of a shaft', () => {
  const game = draw('   ', '# #', '# #', '#@#');
  game.carried.earth = 2;
  game.holding = 'earth';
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
  game.holding = 'earth';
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
  assert.equal(restored?.carried.earth, 1);
  assert.equal(restored?.jobs.length, 1);
  for (const bad of [undefined, null, {}, { ...save, version: 0 }, { ...save, width: 5 }, { ...save, x: -1 }, { ...save, ground: undefined }, { ...save, tiles: save.tiles.map(() => 99) }]) {
    assert.equal(Game.restore(bad), undefined);
  }
});

const recipe = (item: string): typeof RECIPES[number] => RECIPES.find(({ makes }) => makes === item) as typeof RECIPES[number];

test('making something takes what it needs, and a pickaxe is only made once', () => {
  const game = draw('@', '#');
  game.make(recipe('woodPick'));
  assert.equal(game.pick.power, 0);
  game.carried.wood = 9;
  game.make(recipe('ladder'));
  game.make(recipe('woodPick'));
  game.make(recipe('woodPick'));
  assert.deepEqual([game.carried.wood, game.carried.ladder, game.carried.woodPick], [4, 3, 1]);
  assert.equal(game.pick.power, 1);
});

test('what is too hard waits for a pickaxe, and is then dug', () => {
  const game = draw('@  ', '#s#');
  game.tap(1, 1);
  run(game);
  assert.equal(game.missing(1, 1), 'woodPick');
  assert.equal(game.jobs[0].blocked, true);
  game.carried.wood = 4;
  game.make(recipe('woodPick'));
  run(game);
  assert.equal(game.missing(1, 1), undefined);
  assert.equal(game.carried.stone, 1);
  const keys = draw('@s', '##');
  keys.nudge(1, 0);
  assert.deepEqual(keys.jobs, []);
});

test('every pickaxe can be made with what the one before it digs', () => {
  const game = draw(' @ ', '###');
  for (const [item, power] of [['woodPick', 1], ['copperPick', 2], ['ironPick', 3]] as const) {
    const { needs } = recipe(item);
    for (const [need, count] of needs) {
      const tile = { wood: TRUNK, copper: COPPER, iron: IRON }[need as 'wood' | 'copper' | 'iron'];
      game.world.set(0, 1, tile);
      assert.equal(game.missing(0, 1), undefined, `${need} for ${item}`);
      game.carried[need] += count;
    }
    game.make(recipe(item));
    assert.equal(game.pick.power, power);
  }
});

test('a ladder is climbed out of a shaft, and back down without falling', () => {
  const game = draw('    ', '#H##', '#H##', '#@##', '####');
  game.world.set(1, 3, LADDER);
  game.tap(3, 0);
  run(game);
  assert.deepEqual([game.x, game.y], [3, 0]);
  game.tap(1, 0);
  run(game);
  for (const y of [1, 2]) {
    game.nudge(0, 1);
    run(game);
    assert.deepEqual([game.x, game.y], [1, y]);
  }
  game.nudge(0, -1);
  run(game);
  assert.deepEqual([game.x, game.y], [1, 1]);
});

test('up with ladders in hand builds and climbs them', () => {
  const game = draw('   ', '# #', '# #', '#@#', '###');
  game.carried.ladder = 3;
  game.holding = 'ladder';
  for (let i = 0; i < 6; i++) {
    game.nudge(0, -1);
    run(game, 1);
  }
  assert.deepEqual(look(game), [' @ ', '#H#', '#H#', '#H#', '###']);
});

test('a ladder is taken down by a tap, whatever is held, or by a key with shift', () => {
  for (const holding of [undefined, 'ladder', 'earth'] as const) {
    const game = draw('@  H', '####');
    game.carried.earth = 1;
    game.holding = holding;
    game.tap(3, 0);
    run(game);
    assert.equal(game.carried.ladder, 1);
    assert.equal(game.world.get(3, 0), AIR);
  }
  const keys = draw('@H', '##');
  keys.nudge(1, 0, true);
  run(keys);
  assert.deepEqual([keys.x, keys.carried.ladder], [0, 1]);
});

test('up builds only with what is held', () => {
  const game = draw('   ', ' @ ', '###');
  game.carried.stone = 2;
  game.nudge(0, -1);
  assert.deepEqual(game.jobs, []);
  game.holding = 'stone';
  game.nudge(0, -1);
  run(game);
  assert.deepEqual([game.y, game.carried.stone], [0, 1]);
});

test('it says so when there is no way to walk somewhere', () => {
  const game = draw('@# ', ' # ', '###');
  game.tap(2, 1);
  const events = Array.from({ length: 60 }, () => game.step(1 / 60)).flat();
  assert.deepEqual(events, ['lost']);
  assert.deepEqual(game.jobs, []);
});

test('up places a torch in hand where it stands', () => {
  const game = draw('   ', ' @ ', '###');
  game.carried.torch = 2;
  game.nudge(0, -1);
  assert.deepEqual(game.jobs, []);
  game.holding = 'torch';
  game.nudge(0, -1);
  run(game);
  assert.equal(game.world.get(1, 1), TORCH);
  assert.deepEqual([game.x, game.y, game.carried.torch], [1, 1, 1]);
});

test('every world has one relic, shut in with granite', () => {
  for (let seed = 0; seed < 20; seed++) {
    const world = generate(seeded(seed));
    assert.equal(world.tiles.filter((tile) => tile === RELIC).length, 1);
    const place = world.tiles.indexOf(RELIC);
    const [x, y] = [place % world.width, Math.floor(place / world.width)];
    for (const [across, down] of [[x - 1, y], [x + 1, y], [x, y - 1], [x, y + 1]]) {
      assert.equal(world.get(across, down), GRANITE);
    }
  }
});

test('the relic takes the best pickaxe, and bringing it up wins once', () => {
  const game = draw('   ', '@  ', '#H#', '#HR', '###');
  const events = (seconds: number): string[] => Array.from({ length: seconds * 60 }, () => game.step(1 / 60)).flat();
  game.tap(2, 3);
  assert.deepEqual(events(5), []);
  game.carried.ironPick = 1;
  game.tap(2, 3); // cancels it, and orders it again
  game.tap(2, 3);
  assert.deepEqual(events(5), ['found']);
  game.tap(2, 1);
  assert.deepEqual(events(5), ['won']);
  assert.equal(Game.restore(game.save())?.won, true);
  game.tap(0, 1);
  assert.deepEqual(events(5), []);
});

test('a world saved before there was a relic gets one', () => {
  const save = Game.create(3).save();
  const { relic, ...carried } = save.carried;
  assert.equal(relic, 0);
  const tiles = save.tiles.map((tile) => tile === RELIC ? GRANITE : tile);
  const restored = Game.restore({ ...save, tiles, carried });
  assert.equal(restored?.world.tiles.filter((tile) => tile === RELIC).length, 1);
  const place = restored.world.tiles.indexOf(RELIC);
  [restored.x, restored.y] = [place % restored.world.width, Math.floor(place / restored.world.width) - 1];
  assert.equal(restored.hint, 1);
});

test('there is no sign of the relic from anywhere at the surface', () => {
  for (let seed = 0; seed < 20; seed++) {
    const game = Game.create(seed);
    const { world } = game;
    for (let x = 0; x < world.width; x++) {
      for (let y = 0; y <= world.ground[x] + 10; y++) {
        [game.x, game.y] = [x, y];
        assert.equal(game.hint, 0, `world ${seed} at ${x}, ${y}`);
      }
    }
  }
});

test('the sign of the relic rises as the digger gets closer, both down and across', () => {
  const game = Game.create(3);
  const place = game.world.tiles.indexOf(RELIC);
  const [x, y] = [place % game.world.width, Math.floor(place / game.world.width)];
  const at = (across: number, down: number): number => {
    [game.x, game.y] = [across, down];
    return game.hint;
  };
  for (const hints of [Array.from({ length: 30 }, (_, i) => at(x, y - 30 + i)), Array.from({ length: 30 }, (_, i) => at(x - 30 + i, y))]) {
    assert.ok(hints[0] > 0);
    assert.ok(hints.every((hint, i) => i === 0 || hint > hints[i - 1]), String(hints));
    assert.equal(hints[hints.length - 1], 1);
  }
});

test('the sign of the relic stops once it is dug up, and stays stopped after winning', () => {
  const game = draw('   ', '@  ', '#H#', '#HR', '###');
  game.carried.ironPick = 1;
  assert.ok(game.hint > 0);
  game.tap(2, 3);
  run(game, 5);
  assert.equal(game.hint, 0);
  game.tap(2, 1);
  run(game, 5);
  assert.equal(game.won, true);
  game.carried.relic = 0;
  game.world.set(2, 3, RELIC);
  assert.equal(game.hint, 0);
  const gone = draw('@R', '##');
  assert.equal(gone.hint, 1);
  gone.world.set(1, 0, AIR);
  assert.equal(gone.hint, 0);
});

test('one tap from the surface reaches ore 15 tiles down, digging what was shown', () => {
  for (let seed = 0; seed < 10; seed++) {
    const game = Game.create(seed);
    const { world } = game;
    game.carried.woodPick = 1;
    const y = game.y + 16;
    world.set(game.x + 3, y, COPPER);
    game.tap(game.x + 3, y);
    run(game, 1 / 60);
    const [{ route = [] }] = game.jobs;
    assert.ok(route.length > 1);
    const before = world.tiles.slice();
    run(game, 60);
    assert.deepEqual(game.jobs, [], `world ${seed}`);
    assert.equal(game.carried.copper >= 1, true);
    const dug = [...before.keys()].filter((place) => TILES[before[place]].solid && world.tiles[place] === AIR);
    assert.deepEqual(dug, route.map((dig) => dig.y * world.width + dig.x).sort((a, b) => a - b), `world ${seed}`);
  }
});

test('the way dug is the quickest, by how long each tile takes', () => {
  const game = draw('@    ', '#s###', '#ss##', '#su##', '#####'); // around the stone, through earth
  game.carried.woodPick = 1;
  game.tap(2, 3);
  run(game, 20);
  assert.deepEqual([game.carried.copper, game.carried.stone], [1, 0]);
  const short = draw('@  ', 'ss#', 'c##', '###'); // and through one stone, as around it is slower
  short.carried.woodPick = 1;
  short.tap(0, 2);
  run(short, 20);
  assert.deepEqual([short.carried.stone, short.carried.earth], [1, 0]);
});

test('the way never goes through what is built or too hard, and with no other way the job waits', () => {
  for (const [item, tile] of [['earth', EARTH], ['stone', STONE], ['wood', PLANKS]] as const) {
    const game = draw('@  ', '   ', '###', '###', '###');
    game.carried.woodPick = 1;
    for (const x of [0, 1, 2]) {
      game.world.build(x, 2, tile);
    }
    game.tap(1, 4);
    run(game);
    assert.equal(game.jobs[0].blocked, true);
    assert.equal(game.jobs[0].route, undefined);
    assert.equal(game.carried[item], 0);
    game.tap(2, 2); // asked for, it is dug, and that makes a way
    run(game);
    assert.deepEqual(game.jobs, []);
    assert.equal(game.world.get(0, 2), tile);
  }
  const hard = draw('@  ', 'sss', '###', '###');
  hard.tap(1, 3);
  run(hard);
  assert.deepEqual([hard.jobs[0].blocked, hard.jobs[0].route], [true, undefined]);
  hard.carried.wood = 4;
  hard.make(recipe('woodPick'));
  run(hard);
  assert.deepEqual(hard.jobs, []);
});

test('the way never goes through the relic', () => {
  const game = draw('@', 'R', '#', '#');
  game.carried.ironPick = 1;
  game.tap(0, 3);
  run(game);
  assert.equal(game.carried.relic, 0);
  assert.equal(game.jobs[0].blocked, true);
});

test('a tap on the job, or on the way to it, cancels all of it', () => {
  for (const y of [2, 5]) {
    const game = draw('@', '#', '#', '#', '#', '#', '#');
    game.tap(0, 5);
    run(game, 0.1);
    assert.equal(game.jobs[0].route?.length, 5);
    game.tap(0, y);
    assert.deepEqual([game.jobs, game.work], [[], undefined]);
    run(game);
    assert.equal(game.carried.earth, 0);
  }
});

test('a way that is built over on the way is worked out again', () => {
  const game = draw('@  ', '###', '###', '###', '###', '###');
  game.tap(0, 5);
  run(game, 0.4);
  const built = game.jobs[0].route?.[1] ?? { x: 0, y: 0 };
  game.world.build(built.x, built.y, STONE);
  run(game);
  assert.deepEqual(game.jobs, []);
  assert.equal(game.world.get(built.x, built.y), STONE);
});

test('it does not count on ground that it dug away', () => {
  // Straight overhead with rock all around, any stairs would have to double back over themselves
  const game = draw('#####', '#####', '#####', '#####', '#####', '##@##', '#####');
  game.tap(2, 1);
  run(game, 30);
  assert.deepEqual([game.jobs.length, game.jobs[0].route, game.carried.earth], [1, undefined, 0]);
});

test('a tunnel goes on after a reload, and the same taps give the same game', () => {
  const play = (reload: boolean): Game => {
    let game = Game.create(4);
    game.carried.woodPick = 1;
    game.world.set(game.x, game.y + 14, COAL);
    game.tap(game.x, game.y + 14);
    run(game, 1);
    assert.equal(game.jobs.length, 1);
    if (reload) {
      game = Game.restore(structuredClone(game.save())) as Game;
    }
    run(game, 60);
    assert.deepEqual(game.jobs, []);
    return game;
  };
  assert.deepEqual(play(false).save(), play(false).save());
  assert.ok(play(true).carried.coal >= 1);
});

test('what is built is remembered and saved, until it is taken away', () => {
  const game = draw('@  ', '###');
  game.carried.earth = 1;
  game.holding = 'earth';
  game.tap(1, 0);
  run(game);
  assert.equal(game.world.built[1], 1);
  const restored = Game.restore(structuredClone(game.save())) as Game;
  assert.deepEqual(restored.world.built, game.world.built);
  restored.tap(1, 0);
  run(restored);
  assert.equal(restored.world.built[1], 0);
  assert.equal(Game.restore({ ...game.save(), built: new Uint8Array(2) }), undefined);
});

test('a save from before that loads, with what must have been built marked', () => {
  const game = draw('@  |  ', '######', '# pHt#', '######');
  const { built, ...save } = game.save();
  assert.equal(built?.length, 24);
  save.tiles[1] = EARTH; // above the ground
  const restored = Game.restore(save) as Game;
  assert.deepEqual([...restored.world.built.keys()].filter((place) => restored.world.built[place] === 1), [1, 14, 15, 16]);
});

const HOUR = 180; // steps of 20 seconds

function wait (game: Game, times = HOUR): void {
  for (let i = 0; i < times; i++) {
    game.step(20);
  }
}

function fell (game: Game): void {
  game.world.tiles.forEach((tile, place) => {
    if (tile === TRUNK) {
      game.world.set(place % game.world.width, Math.floor(place / game.world.width), AIR);
    }
  });
}

/** The columns with a tree */
const trees = ({ world }: Game): number[] =>
  Array.from({ length: world.width }, (_, x) => x).filter((x) => world.tiles.some((tile, place) => tile === TRUNK && place % world.width === x));

test('a seed gives the numbers it always has, and its state carries on from where it was', () => {
  const random = seeded(1);
  assert.deepEqual([random(), random(), random()], [0.6270739405881613, 0.002735721180215478, 0.5274470399599522]);
  const later = seeded(random.state);
  assert.equal(later(), random());
  const now = seeded(1766448000000); // as a new game is seeded, from the time
  assert.deepEqual([now(), now()], [0.9069944750517607, 0.3361479954328388]);
});

test('trees grow back on a cleared surface, a few at a time, and only so many', () => {
  const game = Game.create(5);
  fell(game);
  const { changes } = game.world;
  game.step(19);
  assert.equal(game.world.changes, changes);
  wait(game, 9); // three minutes
  assert.ok(trees(game).length >= 4, `${trees(game).length} trees`);
  wait(game, 10 * HOUR);
  const grown = trees(game);
  assert.ok(grown.length > 20 && grown.length <= Math.ceil(game.world.width / 6), `${grown.length} trees`);
  assert.ok(grown.every((x, i) => i === 0 || x - grown[i - 1] >= 3));
  for (const x of grown) {
    const tiles = Array.from({ length: game.world.height }, (_, y) => game.world.get(x, y));
    const top = tiles.indexOf(TRUNK);
    const height = tiles.lastIndexOf(TRUNK) + 1 - top;
    assert.ok(height >= 3 && height <= 6, `${height} tall`);
    assert.equal(tiles[top + height], EARTH);
  }
});

test('a tree only grows on natural earth under the sky, and never where the digger or a job is', () => {
  // Columns in fours, each with one kind of thing, so none is too close to a tree to have one
  const kinds = ['open', 'built', 'planks', 'ladder', 'torch', 'stone', 'roof', 'job', 'digger', 'pit'];
  const world = new World(kinds.length * 4, 12);
  const column = (kind: string): number => kinds.indexOf(kind) * 4 + 1;
  for (let x = 0; x < world.width; x++) {
    world.set(x, 11, GRANITE);
  }
  for (const kind of kinds) {
    world.set(column(kind), kind === 'pit' ? 10 : 8, EARTH);
  }
  world.build(column('built'), 8, EARTH);
  world.build(column('planks'), 7, PLANKS);
  world.build(column('ladder'), 7, LADDER);
  world.build(column('torch'), 7, TORCH);
  world.set(column('stone'), 8, STONE);
  world.build(column('roof'), 1, PLANKS);
  const game = new Game(world, { x: column('digger'), y: 7 });
  game.jobs = [{ kind: 'place', item: 'wood', x: column('job'), y: 7, blocked: false }]; // with no wood it waits
  const before = world.tiles.slice();
  wait(game, 20 * HOUR);
  assert.deepEqual(trees(game), [column('open'), column('pit')]);
  assert.ok(before.every((tile, place) => tile === AIR || world.tiles[place] === tile));
  assert.equal(game.jobs.length, 1);
});

test('the same seed and steps give the same trees, with a reload on the way or not', () => {
  const play = (reload: boolean, dt = 0.25): Game => {
    let game = Game.create(6);
    fell(game);
    run(game, 1); // lands
    for (let i = 0; i < 2000 / dt; i++) {
      if (reload && i === Math.floor(730 / dt)) {
        game = Game.restore(structuredClone(game.save())) as Game;
      }
      game.step(dt);
    }
    return game;
  };
  const save = play(false).save();
  assert.ok(trees(play(false)).length > 20);
  assert.deepEqual(play(false).save(), save);
  assert.deepEqual(play(true).save(), save);
  assert.deepEqual(play(false, 1 / 7).save().tiles, save.tiles);
});

test('an older save starts the clock, with the same random numbers each time it is loaded', () => {
  const { clock, random, built, ...old } = Game.create(7).save();
  assert.equal(clock, 0);
  assert.notEqual(random, undefined);
  for (const save of [old, { ...old, built }]) {
    const load = (): Game => Game.restore(structuredClone(save)) as Game;
    assert.equal(load().clock, 0);
    assert.deepEqual(load().save(), load().save());
    const games = [load(), load()];
    games.forEach((game) => {
      fell(game);
      wait(game);
    });
    assert.deepEqual(games[0].save(), games[1].save());
    assert.ok(trees(games[0]).length > 20);
  }
  for (const bad of [{ clock: -1 }, { clock: NaN }, { clock: '1' }, { random: 0.5 }, { random: 2 ** 40 }, { random: '1' }]) {
    assert.equal(Game.restore({ ...old, ...bad }), undefined, JSON.stringify(bad));
  }
});
