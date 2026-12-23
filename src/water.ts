import type { Random } from './random.ts';
import { AIR } from './tiles.ts';
import type { World } from './world.ts';

/** How much a tile holds. It's a lot, so that a wide pool can come to rest nearly flat. */
export const FULL = 240;
/** Times a second that water moves */
export const FLOWS = 20;
const DEEP = FULL / 2; // enough to wade through
const PUDDLE = FULL / 10; // it doesn't spread any thinner than this

/**
 * How much water is in each open tile, beside the tiles so that it can share one with a ladder or a torch.
 * It falls, and evens out sideways, but never rises. None is made, and only building on it loses any.
 * Each move takes it down, or leaves two tiles closer to even, so it always comes to rest.
 */
export class Water {
  readonly levels: Uint8Array;
  private readonly world: World;
  /** Tiles whose water may be able to move, which always has every one that can. So it isn't saved: waking all of them gives the same. */
  private readonly awake = new Set<number>();

  constructor (world: World) {
    this.world = world;
    this.levels = new Uint8Array(world.tiles.length);
  }

  /** Whether levels from a save could be this world's */
  static fits (world: World, levels: unknown): levels is Uint8Array {
    return levels instanceof Uint8Array && levels.length === world.tiles.length &&
      levels.every((level, place) => level === 0 || level <= FULL && !world.solid(place % world.width, Math.floor(place / world.width)));
  }

  load (levels: Uint8Array): void {
    this.levels.set(levels);
    levels.forEach((_, place) => { this.wake(place); });
  }

  get still (): boolean {
    return this.awake.size === 0;
  }

  get (x: number, y: number): number {
    return this.levels[y * this.world.width + x];
  }

  deep (x: number, y: number): boolean {
    return this.get(x, y) >= DEEP;
  }

  /** Adds as much as there's room for, and returns how much that was */
  pour (x: number, y: number, amount: number): number {
    const added = this.world.solid(x, y) ? 0 : Math.min(amount, FULL - this.get(x, y));
    if (added > 0) {
      this.change(x, y, added);
    }
    return added;
  }

  /** For when a tile has been set. Water that's built on goes into the tiles around it, and what they have no room for is lost. */
  disturb (x: number, y: number): void {
    let left = this.get(x, y);
    if (left > 0 && this.world.solid(x, y)) {
      this.change(x, y, -left);
      for (const [across, down] of [[x, y + 1], [x - 1, y], [x + 1, y], [x, y - 1]]) {
        left -= this.pour(across, down, left);
      }
    }
    this.wakeAround(x, y);
  }

  /** Moves everything that can move, once. The tick is a count of these, which takes turns at going left or right first. */
  flow (tick: number): void {
    if (this.still) {
      return;
    }
    const { width } = this.world;
    const way = tick % 2 === 0 ? 1 : -1;
    const moving = [...this.awake].filter((place) => this.canMove(place % width, Math.floor(place / width)))
      .map((place) => ({ x: place % width, y: Math.floor(place / width) }))
      .sort((a, b) => b.y - a.y || (a.x - b.x) * way); // from the bottom, so it falls one tile at a time
    this.awake.clear();
    for (const { x, y } of moving) {
      this.move(x, y, x, y + 1, this.drop(x, y));
      for (const side of [x - way, x + way]) {
        this.move(x, y, side, y, this.share(x, y, side));
      }
    }
  }

  private canMove (x: number, y: number): boolean {
    return this.drop(x, y) > 0 || this.share(x, y, x - 1) > 0 || this.share(x, y, x + 1) > 0;
  }

  /** How much would fall from here */
  private drop (x: number, y: number): number {
    return this.world.solid(x, y + 1) ? 0 : Math.min(this.get(x, y), FULL - this.get(x, y + 1));
  }

  /** How much would go to one side, to make the two even */
  private share (x: number, y: number, side: number): number {
    if (this.world.solid(side, y)) {
      return 0;
    }
    const there = this.get(side, y);
    const half = Math.floor((this.get(x, y) - there) / 2);
    return half > 0 && there + half >= PUDDLE ? half : 0;
  }

  private move (x: number, y: number, across: number, down: number, amount: number): void {
    if (amount > 0) {
      this.change(x, y, -amount);
      this.change(across, down, amount);
    }
  }

  private change (x: number, y: number, by: number): void {
    this.levels[y * this.world.width + x] += by;
    this.wakeAround(x, y);
  }

  /** Wakes what a change here could let move, which is never what's below */
  private wakeAround (x: number, y: number): void {
    for (const [across, down] of [[x, y], [x - 1, y], [x + 1, y], [x, y - 1]]) {
      if (this.world.has(across, down)) {
        this.wake(down * this.world.width + across);
      }
    }
  }

  private wake (place: number): void {
    if (this.levels[place] > 0) {
      this.awake.add(place);
    }
  }
}

const POOLS = 100; // tries at one, in a world of the usual size
const DEEPEST = 5; // rows
const BIGGEST = 90; // tiles

/** Fills the bottoms of some caves, to a level, so it's all at rest */
export function pools (world: World, random: Random, tries = POOLS): void {
  for (; tries > 0; tries--) {
    let [x, y] = [Math.floor(random() * world.width), Math.floor(random() * world.height)];
    const rows = 1 + Math.floor(random() * DEEPEST);
    const surface = Math.round(FULL * (0.4 + 0.6 * random()));
    if (world.get(x, y) !== AIR || !world.underground(x, y)) {
      continue;
    }
    ({ x, y } = world.landing(x, y));
    for (let top = y - rows + 1; top <= y; top++) {
      const found = basin(world, x, y, top);
      if (found !== undefined) {
        found.forEach((place) => {
          const down = Math.floor(place / world.width);
          world.water.pour(place % world.width, down, down === top ? surface : FULL);
        });
        break;
      }
    }
  }
  world.water.flow(0); // nothing can move, so this only lets it rest
}

/** Everywhere open that joins up with a tile without going above a row, or undefined if that's too big, wet already or in the open */
function basin (world: World, x: number, y: number, top: number): Set<number> | undefined {
  const { width, water } = world;
  const found = new Set([y * width + x]);
  for (const place of found) { // it grows as it goes
    const [across, down] = [place % width, Math.floor(place / width)];
    if (found.size > BIGGEST || water.get(across, down) > 0 || !world.underground(across, down)) {
      return undefined;
    }
    for (const [nextX, nextY] of [[across - 1, down], [across + 1, down], [across, down - 1], [across, down + 1]]) {
      if (nextY >= top && !world.solid(nextX, nextY)) {
        found.add(nextY * width + nextX);
      }
    }
  }
  return found;
}
