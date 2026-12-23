import { HARM, drop } from './falls.ts';
import { Queue } from './queue.ts';
import type { Footing, Point, World } from './world.ts';

export const WALK = 0.13; // seconds a tile
export const FALL = 0.05;
export const WADE = 2; // times as long, into deep water

const UNSEEN = -1;

/**
 * Everywhere that can be walked to from one tile, and the shortest way there.
 * A way with a fall that hurts is only taken when there's no other, and then the one that hurts least.
 */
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
    const falls: [place: number, to: number, harm: number][] = []; // moves that start a fall that hurts
    for (const place of queue) { // it grows as it goes
      const x = place % world.width;
      const y = Math.floor(place / world.width);
      for (const next of moves(world, x, y)) {
        const to = next.y * world.width + next.x;
        if (this.from[to] === UNSEEN) {
          // A fall is only counted where it starts, and none starts on the way up
          const harm = next.y < y ? 0 : drop(world, next.x, next.y);
          if (harm > 0 && world.stands(x, y)) {
            falls.push([place, to, harm]);
          } else {
            this.from[to] = place;
            this.steps[to] = this.steps[place] + 1;
            queue.push(to);
          }
        }
      }
    }
    if (falls.length > 0) {
      this.fallFrom(falls);
    }
  }

  /** Carries on to what takes a fall to get to, cheapest first. What's been found already needs none, so it stays. */
  private fallFrom (falls: ReadonlyArray<readonly [place: number, to: number, harm: number]>): void {
    const { world, from, steps } = this;
    const queue = new Queue();
    const offer = (place: number, to: number, harm: number): void => {
      const cost = steps[place] + 1 + HARM * harm;
      if (from[to] === UNSEEN || cost < steps[to]) {
        from[to] = place;
        steps[to] = cost;
        queue.add(cost, to);
      }
    };
    falls.forEach((fall) => { offer(...fall); });
    for (let next = queue.take(); next !== undefined; next = queue.take()) {
      const [cost, place] = next;
      if (cost > steps[place]) {
        continue; // a cheaper way there turned up
      }
      const x = place % world.width;
      const y = Math.floor(place / world.width);
      const stands = world.stands(x, y);
      for (const to of moves(world, x, y)) {
        offer(place, to.y * world.width + to.x, stands ? drop(world, to.x, to.y) : 0);
      }
    }
  }

  /** How many moves away it is, with far more added for each point of health a fall on the way takes, or Infinity */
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
