import type { Random } from './random.ts';
import { sprout } from './trees.ts';
import { FLOWS } from './water.ts';
import type { World } from './world.ts';

const SPROUT = 20; // seconds between tries at growing a tree

/**
 * What the world does by itself as the clock goes from one time to another: water moves, and a tree is tried for each time one is due.
 * The columns in use, where none can grow, are only asked for then.
 */
export function pass (world: World, random: Random, from: number, to: number, used: () => number[]): void {
  const last = Math.floor(to * FLOWS);
  for (let tick = Math.floor(from * FLOWS) + 1; tick <= last; tick++) {
    world.water.flow(tick);
    if (tick % (SPROUT * FLOWS) === 0) {
      sprout(world, random, used());
    }
  }
}
