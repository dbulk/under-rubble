import assert from 'node:assert/strict';
import { test } from 'node:test';
import { Game } from '../src/game.ts';
import { pose, type Pose } from '../src/pose.ts';
import { AIR, EARTH, LADDER } from '../src/tiles.ts';
import { World } from '../src/world.ts';

/** Open air over a floor of earth at row 6, with the digger standing on it */
function flat (x = 5): Game {
  const world = new World(20, 10);
  for (let y = 6; y < 10; y++) {
    for (let across = 0; across < 20; across++) {
      world.set(across, y, EARTH);
    }
  }
  return new Game(world, { x, y: 5 });
}

/** Plays a while, taking the pose as often as a screen would */
function play (game: Game, seconds: number, still = false, before?: Pose): Pose[] {
  const poses: Pose[] = [];
  for (let i = 1, last = before; i <= seconds * 240; i++) {
    game.step(1 / 240);
    if (i % 4 === 0) {
      poses.push(last = pose(game, last, still));
    }
  }
  return poses;
}

const doings = (poses: Pose[]): string[] => [...new Set(poses.map(({ doing }) => doing))];

test('standing, with the best pickaxe carried or bare hands', () => {
  const game = flat();
  assert.deepEqual(pose(game), { doing: 'stand', facing: 1, aim: { x: 0, y: 0 }, frame: 0, pick: undefined, clock: 0 });
  Object.assign(game.carried, { woodPick: 1, copperPick: 1 });
  assert.equal(pose(game).pick, 'copperPick');
});

test('it faces the way it last moved, and keeps facing that way', () => {
  const game = flat();
  game.tap(3, 5);
  const poses = play(game, 1);
  assert.equal(poses[0].doing, 'walk');
  assert.equal(poses[0].facing, -1);
  assert.deepEqual([poses[poses.length - 1].doing, poses[poses.length - 1].facing], ['stand', -1]);
  game.tap(5, 5);
  assert.equal(play(game, 1, false, poses[poses.length - 1]).pop()?.facing, 1);
});

test('a step runs on over several tiles, with no standing between them', () => {
  for (const [to, facing] of [[11, 1], [1, -1]]) {
    const game = flat(6);
    game.tap(to, 5);
    const poses = play(game, 0.64);
    assert.deepEqual(doings(poses), ['walk']);
    assert.ok(poses.every((each) => each.facing === facing));
    const frames = poses.map(({ frame }) => frame).filter((frame, i, all) => frame !== all[i - 1]);
    // Each follows the last around the cycle of four, two to a tile
    assert.ok(frames.length >= 8, `${frames}`);
    frames.slice(1).forEach((frame, i) => { assert.equal(frame, (frames[i] + 1) % 4, `${frames}`); });
  }
});

test('climbing a ladder, and falling', () => {
  const game = flat();
  for (const y of [3, 4, 5]) {
    game.world.set(5, y, LADDER);
  }
  game.jobs = [{ kind: 'walk', x: 5, y: 3, blocked: false }]; // a tap on a ladder would take it down
  const up = play(game, 0.25);
  assert.deepEqual(doings(up), ['climb']);
  assert.deepEqual([...new Set(up.map(({ frame }) => frame))].sort(), [0, 1]);
  const high = flat();
  high.y = 0;
  assert.equal(pose(high).doing, 'fall');
  const fall = play(high, 0.24);
  assert.deepEqual(doings(fall), ['fall']);
});

test('digging swings toward the tile, all around and underfoot', () => {
  for (const [dx, dy] of [[1, 0], [1, 1], [0, 1], [-1, 1], [-1, 0], [-1, -1], [0, -1], [1, -1]]) {
    const game = flat();
    game.world.set(5 + dx, 5 + dy, EARTH);
    if (dx !== 0 && dy < 0) {
      game.world.set(5, 4, AIR);
    }
    game.tap(5 + dx, 5 + dy);
    game.step(1 / 240);
    const poses = [pose(game), ...play(game, 0.5)].filter(({ doing }) => doing === 'dig');
    assert.deepEqual(poses[0].aim, { x: dx, y: dy });
    assert.equal(poses[0].facing, dx || 1);
    assert.deepEqual([...new Set(poses.map(({ frame }) => frame))].sort(), [0, 1, 2]);
  }
});

test('building and driving off a creature', () => {
  const game = flat();
  game.carried.earth = 1;
  game.holding = 'earth';
  game.tap(4, 5);
  game.step(1 / 240);
  assert.deepEqual([pose(game).doing, pose(game).facing, pose(game).frame], ['build', -1, 0]);
  const other = flat();
  other.creatures.add('lurker', { x: 4, y: 5 });
  other.tap(4, 5);
  other.step(1 / 240);
  assert.deepEqual([pose(other).doing, pose(other).facing], ['drive', -1]);
});

test('with reduced motion there is one still pose for each thing it does', () => {
  const game = flat();
  for (const y of [3, 4, 5]) {
    game.world.set(12, y, LADDER);
  }
  game.world.set(8, 5, EARTH);
  game.carried.earth = 1;
  const seen = new Map<string, Set<number>>();
  const watch = (seconds: number): void => {
    for (const { doing, frame } of play(game, seconds, true)) {
      seen.set(doing, (seen.get(doing) ?? new Set()).add(frame));
    }
  };
  game.tap(8, 5); // dig
  watch(1);
  game.holding = 'earth';
  game.tap(8, 5); // build
  watch(1);
  game.holding = undefined;
  game.jobs = [{ kind: 'walk', x: 12, y: 3, blocked: false }]; // walk and climb
  watch(2);
  game.y = 0;
  game.x = 2; // fall
  watch(1);
  assert.deepEqual([...seen.keys()].sort(), ['build', 'climb', 'dig', 'fall', 'stand', 'walk']);
  for (const [doing, frames] of seen) {
    assert.equal(frames.size, 1, doing);
  }
});
