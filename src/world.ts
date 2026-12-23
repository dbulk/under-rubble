import type { Random } from './random.ts';
import { AIR, EARTH, TILES } from './tiles.ts';

export const WIDTH = 256;
export const HEIGHT = 96;

export interface Point {
  readonly x: number
  readonly y: number
}

/** A grid of tiles, with y going down. Outside it everything is solid, and can't be dug. */
export class World {
  readonly width: number;
  readonly height: number;
  readonly tiles: Uint8Array;
  /** Where the ground started in each column, before any digging. Air above it is sky, and below it is a cave. */
  readonly ground: Uint8Array;

  constructor (width: number, height: number, tiles = new Uint8Array(width * height), ground?: Uint8Array) {
    this.width = width;
    this.height = height;
    this.tiles = tiles;
    this.ground = ground ?? Uint8Array.from({ length: width }, (_, x) => this.landing(x, 0).y + 1);
  }

  has (x: number, y: number): boolean {
    return x >= 0 && y >= 0 && x < this.width && y < this.height;
  }

  get (x: number, y: number): number {
    return this.tiles[y * this.width + x];
  }

  set (x: number, y: number, tile: number): void {
    this.tiles[y * this.width + x] = tile;
  }

  solid (x: number, y: number): boolean {
    return !this.has(x, y) || TILES[this.get(x, y)].solid;
  }

  underground (x: number, y: number): boolean {
    return y >= this.ground[x];
  }

  /** Where something dropped from here would land */
  landing (x: number, y: number): Point {
    while (!this.solid(x, y + 1)) {
      y++;
    }
    return { x, y };
  }
}

const SURFACE = 24; // how far down the ground is, on average
const CRUST = 4; // earth left over the highest caves
const CAVE = 0.44; // how much is open before smoothing
const SMOOTHING = 5;

/** Hills over earth with caves in it */
export function generate (random: Random, width = WIDTH, height = HEIGHT): World {
  const world = new World(width, height);
  const waves = [[6, 90], [3, 37], [1.2, 13]].map(([size, length]) => ({ size, length, phase: random() * Math.PI * 2 }));
  for (let x = 0; x < width; x++) {
    const hill = waves.reduce((sum, { size, length, phase }) => sum + size * Math.sin(x / length * Math.PI * 2 + phase), 0);
    const surface = Math.round(SURFACE + hill);
    world.ground[x] = surface;
    for (let y = surface; y < height; y++) {
      world.set(x, y, y > surface + CRUST && random() < CAVE ? AIR : EARTH);
    }
  }
  // Each tile becomes what most of those around it are, which turns noise into caves
  for (let i = 0; i < SMOOTHING; i++) {
    const before = new World(width, height, world.tiles.slice());
    const depth = new Uint8Array(width); // how much earth there has been so far, down each column
    for (let y = 0; y < height; y++) {
      for (let x = 0; x < width; x++) {
        if (depth[x] <= CRUST) { // the sky, and the crust under it
          depth[x] += before.get(x, y) === EARTH ? 1 : 0;
          continue;
        }
        let around = 0;
        for (let dy = -1; dy <= 1; dy++) {
          for (let dx = -1; dx <= 1; dx++) {
            around += before.solid(x + dx, y + dy) ? 1 : 0;
          }
        }
        world.set(x, y, around >= 5 ? EARTH : AIR);
      }
    }
  }
  return world;
}
