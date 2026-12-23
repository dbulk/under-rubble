import assert from 'node:assert/strict';
import { test } from 'node:test';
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
