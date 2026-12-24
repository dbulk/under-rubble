import type { Footing, Point, World } from './world.ts';

// Health, and the falls that take it away

export const HEALTH = 10;
export const HEAL = 6; // seconds to get one back
export const SAFE = 4; // tiles that can be fallen without harm, which most drops in caves are within
/** How much worse than any way around it a point of damage is, to whoever's looking for a way */
export const HARM = 1e6;

/** What landing takes from health after falling this many tiles */
export function damage (tiles: number): number {
  return Math.max(0, tiles - SAFE);
}

/** What a fall from here would take from health, which is nothing with footing */
export function drop (world: Footing, x: number, y: number): number {
  let fallen = 0;
  while (!world.stands(x, y)) {
    y++;
    fallen = world.water.deep(x, y) ? 0 : fallen + 1;
  }
  return damage(fallen);
}

/** The world as it will be after some digging */
export class Dug implements Footing {
  private readonly world: World;
  private readonly gone: readonly number[];

  constructor (world: World, gone: readonly number[]) {
    this.world = world;
    this.gone = gone;
  }

  get water (): Footing['water'] {
    return this.world.water;
  }

  solid (x: number, y: number): boolean {
    return this.world.solid(x, y) && !this.gone.includes(y * this.world.width + x);
  }

  climbs (x: number, y: number): boolean {
    return this.world.climbs(x, y) && !this.gone.includes(y * this.world.width + x);
  }

  stands (x: number, y: number): boolean {
    return this.solid(x, y + 1) || this.climbs(x, y) || this.climbs(x, y + 1);
  }
}

/**
 * Where someone knocked out wakes: at the surface where the digger started, or in the nearest column where that
 * hasn't been dug away. What's been built there is stood on. It's never inside anything, or above a fall.
 */
export function wakingSpot (world: World): Point | undefined {
  const middle = Math.floor(world.width / 2);
  for (let off = 0; off < world.width; off++) {
    for (const x of [middle - off, middle + off]) {
      let y = x >= 0 && x < world.width ? world.ground[x] - 1 : -1;
      while (y >= 0 && world.solid(x, y)) {
        y--;
      }
      if (y >= 0 && world.stands(x, y)) {
        return { x, y };
      }
    }
  }
  const place = world.tiles.findIndex((_, at) => {
    const [x, y] = [at % world.width, Math.floor(at / world.width)];
    return !world.solid(x, y) && world.stands(x, y);
  });
  return place < 0 ? undefined : { x: place % world.width, y: Math.floor(place / world.width) };
}
