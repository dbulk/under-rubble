import assert from 'node:assert/strict';
import { test } from 'node:test';
import { DAY, DAWN, NIGHT, NIGHTFALL, daylight } from '../src/day.ts';
import { Game } from '../src/game.ts';
import { BRIGHTEST, Light } from '../src/light.ts';
import { AIR, EARTH, TILES, TORCH } from '../src/tiles.ts';
import { World } from '../src/world.ts';

/** Earth under one row of sky */
function buried (): { world: World, light: Light } {
  const world = new World(21, 40, new Uint8Array(21 * 40).fill(EARTH, 21));
  const light = new Light();
  light.update(world);
  return { world, light };
}

test('the sky is bright, the ground is lit on top, and deep down is dark', () => {
  const { light } = buried();
  assert.equal(light.get(5, 0), BRIGHTEST);
  assert.ok(light.get(5, 1) > 0 && light.get(5, 1) < BRIGHTEST);
  assert.equal(light.get(5, 20), 0);
});

test('daylight fades down a shaft', () => {
  const { world, light } = buried();
  for (let y = 1; y < 30; y++) {
    world.set(5, y, AIR);
  }
  light.update(world);
  assert.equal(light.get(5, 5), BRIGHTEST - 5);
  assert.equal(light.get(5, 25), 0);
});

test('a torch lights a cave, evenly on both sides, until it is taken away', () => {
  const { world, light } = buried();
  for (let x = 5; x <= 15; x++) {
    world.set(x, 30, AIR);
  }
  world.set(10, 30, TORCH);
  light.update(world);
  assert.equal(light.get(10, 30), TILES[TORCH].glow);
  assert.equal(light.get(7, 30), light.get(13, 30));
  assert.ok(light.get(7, 30) > light.get(6, 30));
  world.set(10, 30, AIR);
  light.update(world);
  assert.equal(light.get(10, 30), 0);
});

test('the sky is bright by day and dimmer by night, a level at a time, every day the same', () => {
  const day = Array.from({ length: DAY * 10 }, (_, i) => daylight(i / 10));
  assert.equal(day[0], BRIGHTEST);
  assert.ok(day.indexOf(NIGHT) > day.length / 2, 'most of the first half is day');
  assert.equal(daylight((NIGHTFALL + DAWN) / 2), NIGHT);
  assert.equal(Math.min(...day), NIGHT);
  day.forEach((level, i) => {
    assert.ok(Number.isInteger(level));
    assert.ok(Math.abs(level - day[(i + 1) % day.length]) <= 1, `a jump at ${i / 10}`);
  });
  for (let time = 0; time < DAY; time += 7) {
    assert.equal(daylight(time + 3 * DAY), daylight(time));
  }
});

test('the light is only worked out again when the sky level or the world changes', () => {
  const { world, light } = buried();
  light.update(world, NIGHT);
  assert.equal(light.get(5, 0), NIGHT);
  world.tiles[5] = TORCH; // behind its back, so only working it out again would see it
  light.update(world, NIGHT);
  assert.equal(light.get(5, 0), NIGHT);
  light.update(world, NIGHT + 1);
  assert.equal(light.get(5, 0), TILES[TORCH].glow);
});

test('a cave away from any opening is the same day and night', () => {
  const { world, light } = buried();
  for (let x = 5; x <= 15; x++) {
    world.set(x, 30, AIR);
  }
  world.set(10, 30, TORCH);
  const cave = (sky: number): number[] => {
    light.update(world, sky);
    return Array.from({ length: world.width * 20 }, (_, i) => light.get(i % world.width, 20 + Math.floor(i / world.width)));
  };
  assert.deepEqual(cave(NIGHT), cave(BRIGHTEST));
});

test('a new game starts in the morning, and so does a save from before there was a clock', () => {
  const { clock, ...old } = Game.create(7).save();
  assert.equal(clock, 0);
  for (const game of [Game.create(7), Game.restore(old)]) {
    assert.equal(game?.daylight, BRIGHTEST);
  }
  assert.equal(Game.restore({ ...old, clock: (NIGHTFALL + DAWN) / 2 })?.daylight, NIGHT);
});
