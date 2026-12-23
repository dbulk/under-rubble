import type { Random } from './random.ts';
import { AIR, EARTH, TRUNK } from './tiles.ts';
import type { World } from './world.ts';

const SHORTEST = 3;
const TALLEST = 6;
const APART = 3; // columns from one tree to the next, at least
const ROOM = 6; // columns of world for each tree, at most, which is about as many as it starts with

/**
 * Tries to grow a tree up one column, picked at random, so most of the time nothing happens once there are plenty.
 * It takes natural earth with only air above it, however far that has been dug down. Columns in use are left alone.
 */
export function sprout (world: World, random: Random, used: readonly number[]): void {
  const x = Math.floor(random() * world.width);
  const tall = SHORTEST + Math.floor(random() * (TALLEST - SHORTEST + 1));
  let y = 0;
  while (y < world.height && world.get(x, y) === AIR) {
    y++;
  }
  if (y < SHORTEST || y === world.height || world.get(x, y) !== EARTH || world.built[y * world.width + x] === 1 || used.includes(x)) {
    return;
  }
  const trees = new Set<number>(); // the columns with one
  world.tiles.forEach((tile, place) => {
    if (tile === TRUNK) {
      trees.add(place % world.width);
    }
  });
  if (trees.size >= world.width / ROOM || [...trees].some((other) => Math.abs(other - x) < APART)) {
    return;
  }
  for (let up = 1; up <= Math.min(tall, y); up++) {
    world.set(x, y - up, TRUNK);
  }
}
