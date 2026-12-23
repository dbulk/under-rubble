import type { Footing, Point, World } from './world.ts';

export const WALK = 0.13; // seconds a tile
export const FALL = 0.05;
export const WADE = 2; // times as long, into deep water

const UNSEEN = -1;

/** Everywhere that can be walked to from one tile, and the shortest way there */
export class Paths {
  private readonly world: World;
  private readonly start: number;
  private readonly from: Int32Array; // the tile before each, or UNSEEN
  private readonly steps: Int32Array;

  constructor (world: World, { x, y }: Point) {
    this.world = world;
    this.start = y * world.width + x;
    this.from = new Int32Array(world.tiles.length).fill(UNSEEN);
    this.steps = new Int32Array(world.tiles.length);
    this.from[this.start] = this.start;
    const queue = [this.start];
    for (const place of queue) { // it grows as it goes
      for (const next of moves(world, place % world.width, Math.floor(place / world.width))) {
        const to = next.y * world.width + next.x;
        if (this.from[to] === UNSEEN) {
          this.from[to] = place;
          this.steps[to] = this.steps[place] + 1;
          queue.push(to);
        }
      }
    }
  }

  /** How many moves away it is, or Infinity */
  distance (x: number, y: number): number {
    const place = y * this.world.width + x;
    return this.world.has(x, y) && this.from[place] !== UNSEEN ? this.steps[place] : Infinity;
  }

  /** The first move on the way to somewhere that can be reached, or undefined when already there */
  first (x: number, y: number): Point | undefined {
    let place = y * this.world.width + x;
    if (place === this.start) {
      return undefined;
    }
    while (this.from[place] !== this.start) {
      place = this.from[place];
    }
    return { x: place % this.world.width, y: Math.floor(place / this.world.width) };
  }
}

/** One move: along, up a step, or up or down a ladder. With nothing to stand on, the only way is down. */
export function moves (world: Footing, x: number, y: number): Point[] {
  const below = { x, y: y + 1 };
  if (!world.stands(x, y)) {
    return [below];
  }
  const found: Point[] = [];
  if (world.climbs(x, y) && !world.solid(x, y - 1)) {
    found.push({ x, y: y - 1 });
  }
  if (!world.solid(x, y + 1)) {
    found.push(below);
  }
  for (const side of [x - 1, x + 1]) {
    if (!world.solid(side, y)) {
      found.push({ x: side, y });
    } else if (!world.solid(x, y - 1) && !world.solid(side, y - 1)) {
      found.push({ x: side, y: y - 1 });
    }
  }
  return found;
}
