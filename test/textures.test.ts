import assert from 'node:assert/strict';
import { test } from 'node:test';
import { BOTTOM, LEFT, PATTERN_NAMES, RIGHT, TEXELS, TOP, VARIANTS, grassy, openSides, pattern, variant } from '../src/textures.ts';
import { AIR, EARTH, LADDER, TRUNK } from '../src/tiles.ts';
import { World } from '../src/world.ts';

test('a place always has the same version, and they are spread evenly with no pattern', () => {
  assert.deepEqual([variant(0, 0), variant(1, 0), variant(0, 1), variant(100, 50), variant(255, 95)], [0, 6, 5, 3, 1]);
  const [width, height] = [256, 96];
  const counts = new Array<number>(VARIANTS).fill(0);
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      counts[variant(x, y)]++;
    }
  }
  const even = width * height / VARIANTS;
  counts.forEach((count) => { assert.ok(Math.abs(count - even) < even / 10, `${counts}`); });
  // Few are the same as one a little way off, in any direction
  for (let across = 0; across <= 8; across++) {
    for (let down = across === 0 ? 1 : 0; down <= 8; down++) {
      let same = 0;
      for (let y = 0; y < 64; y++) {
        for (let x = 0; x < 64; x++) {
          same += variant(x, y) === variant(x + across, y + down) ? 1 : 0;
        }
      }
      assert.ok(same / 4096 < 2 / VARIANTS, `${across}, ${down}: ${same}`);
    }
  }
});

test('each version of a pattern is drawn the same every time, inside its square, and unlike the others', () => {
  for (const name of PATTERN_NAMES) {
    const drawn = Array.from({ length: VARIANTS }, (_, version) => {
      const dots: string[] = [];
      pattern(name, version, (color, x, y, across = 1, down = 1) => {
        assert.ok(x >= 0 && y >= 0 && x < TEXELS && y < TEXELS && across >= 0 && down >= 0, `${name} at ${x}, ${y}`);
        dots.push([color, x, y, across, down].join());
      });
      const again: string[] = [];
      pattern(name, version, (color, x, y, across = 1, down = 1) => { again.push([color, x, y, across, down].join()); });
      assert.deepEqual(again, dots);
      return dots.join(' ');
    });
    assert.equal(new Set(drawn).size, VARIANTS, name);
  }
});

test('edges are on the sides that face something open, and follow digging and building', () => {
  const world = new World(3, 3, new Uint8Array(9).fill(EARTH));
  assert.equal(openSides(world, 1, 1), 0);
  assert.equal(openSides(world, 0, 0), 0, 'outside the world is solid');
  for (const [x, y, side] of [[1, 0, TOP], [2, 1, RIGHT], [1, 2, BOTTOM], [0, 1, LEFT]]) {
    world.set(x, y, AIR);
    assert.equal(openSides(world, 1, 1), side);
    world.set(x, y, LADDER);
    assert.equal(openSides(world, 1, 1), side, 'a ladder is open');
    world.set(x, y, EARTH);
    assert.equal(openSides(world, 1, 1), 0);
  }
});

test('grass is under open sky only', () => {
  const world = new World(3, 4, new Uint8Array(12).fill(EARTH), Uint8Array.of(1, 1, 1));
  assert.equal(grassy(world, 1, 1), false);
  world.set(1, 0, AIR);
  assert.equal(grassy(world, 1, 1), true);
  world.set(1, 0, TRUNK);
  assert.equal(grassy(world, 1, 1), true);
  world.set(1, 1, AIR);
  assert.equal(grassy(world, 1, 2), false, 'the bottom of a hole');
  world.set(1, 1, EARTH);
  world.set(1, 0, AIR);
  world.water.pour(1, 0, 100);
  assert.equal(grassy(world, 1, 1), false, 'under water');
});
