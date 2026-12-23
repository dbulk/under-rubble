import type { Random } from './random.ts';
import { AIR, COAL, COPPER, EARTH, GRANITE, IRON, LADDER, PLANKS, RELIC, STONE, TILES, TORCH, TRUNK } from './tiles.ts';
import { Water, pools } from './water.ts';

export const WIDTH = 256;
export const HEIGHT = 96;

export interface Point {
  readonly x: number
  readonly y: number
}

/** What it takes to know where someone can go */
export interface Footing {
  solid: (x: number, y: number) => boolean
  climbs: (x: number, y: number) => boolean
  /** Whether someone here stays up, with ground underfoot or a ladder to hold */
  stands: (x: number, y: number) => boolean
  /** Deep water breaks a fall */
  readonly water: { deep: (x: number, y: number) => boolean }
}

/** A grid of tiles, with y going down. Outside it everything is solid, and can't be dug. */
export class World implements Footing {
  readonly width: number;
  readonly height: number;
  readonly tiles: Uint8Array;
  /** Where the ground started in each column, before any digging. Air above it is sky, and below it is a cave. */
  readonly ground: Uint8Array;
  /** 1 for each tile the player put there, which looks the same as one that was always there */
  readonly built: Uint8Array;
  /** It moves without counting as a change, as neither light nor the way anywhere depends on it */
  readonly water: Water;
  /** How many times a tile has been set, to tell when it's different */
  changes = 0;

  constructor (width: number, height: number, tiles = new Uint8Array(width * height), ground?: Uint8Array, built = new Uint8Array(width * height)) {
    this.width = width;
    this.height = height;
    this.tiles = tiles;
    this.built = built;
    this.water = new Water(this);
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
    this.built[y * this.width + x] = 0;
    this.changes++;
    this.water.disturb(x, y);
  }

  build (x: number, y: number, tile: number): void {
    this.set(x, y, tile);
    this.built[y * this.width + x] = 1;
  }

  /** Marks what must have been built, for a save from before that was kept. Earth and stone put back underground can't be told apart. */
  guessBuilt (): void {
    this.tiles.forEach((tile, place) => {
      const [x, y] = [place % this.width, Math.floor(place / this.width)];
      if ([PLANKS, LADDER, TORCH].includes(tile) || TILES[tile].solid && !this.underground(x, y)) {
        this.built[place] = 1;
      }
    });
  }

  solid (x: number, y: number): boolean {
    return !this.has(x, y) || TILES[this.get(x, y)].solid;
  }

  underground (x: number, y: number): boolean {
    return y >= this.ground[x];
  }

  climbs (x: number, y: number): boolean {
    return this.has(x, y) && TILES[this.get(x, y)].climbs === true;
  }

  stands (x: number, y: number): boolean {
    return this.solid(x, y + 1) || this.climbs(x, y) || this.climbs(x, y + 1);
  }

  /** Where someone dropped from here would stop */
  landing (x: number, y: number): Point {
    while (!this.stands(x, y)) {
      y++;
    }
    return { x, y };
  }
}

const SURFACE = 24; // how far down the ground is, on average
const CRUST = 4; // earth left over the highest caves
const CAVE = 0.44; // how much is open before smoothing
const SMOOTHING = 5;
const STONY = 0.2; // how far down it turns to stone, from the ground at 0 to the bottom at 1
const FLOOR = 7; // rows of granite at the bottom, on average

const ASTRAY = 30; // columns the relic can be from the middle, where the digger starts

/** Ores, in veins between two depths, from the ground at 0 to the bottom at 1. The count is for a world of the usual size. */
const VEINS = [
  { tile: COAL, from: 0.08, to: 0.9, count: 70, size: 9 },
  { tile: COPPER, from: 0.12, to: 0.7, count: 60, size: 7 },
  { tile: IRON, from: 0.45, to: 0.95, count: 55, size: 6 }
];

/** Hills with trees on them, over earth, then stone, then granite, with caves, ores and pools in it */
export function generate (random: Random, width = WIDTH, height = HEIGHT): World {
  const world = hollow(random, width, height);
  layer(world, random);
  veins(world, random);
  plant(world, random);
  bury(world, Math.floor(width / 2 + (random() - 0.5) * 2 * ASTRAY));
  pools(world, random); // last, so a seed's tiles are what they were before there was water
  return world;
}

/** Hills over earth with caves in it */
function hollow (random: Random, width: number, height: number): World {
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

/** Smoothly changing numbers from 0 to 1, about this many tiles from high to low */
function noise (random: Random, width: number, height: number, size: number): (x: number, y: number) => number {
  const across = Math.ceil(width / size) + 1;
  const points = Array.from({ length: across * (Math.ceil(height / size) + 1) }, () => random());
  const ease = (part: number): number => part * part * (3 - 2 * part);
  return (x, y) => {
    const [column, row] = [Math.floor(x / size), Math.floor(y / size)];
    const [right, down] = [ease(x / size - column), ease(y / size - row)];
    const along = (corner: number): number => points[corner] * (1 - right) + points[corner + 1] * right;
    const corner = row * across + column;
    return along(corner) * (1 - down) + along(corner + across) * down;
  };
}

/** Turns earth to stone further down, and to granite at the bottom */
function layer (world: World, random: Random): void {
  const { width, height, ground } = world;
  const wobble = noise(random, width, height, 9);
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      if (world.get(x, y) !== EARTH) {
        continue;
      }
      const off = wobble(x, y) - 0.5;
      const depth = (y - ground[x]) / (height - ground[x]);
      if (y >= height - FLOOR + off * 6) {
        world.set(x, y, GRANITE);
      } else if (y > ground[x] + CRUST && depth + off * 0.5 > STONY) {
        world.set(x, y, STONE);
      }
    }
  }
}

/** Each vein wanders from where it starts, and doesn't fill caves */
function veins (world: World, random: Random): void {
  const { width, height, ground } = world;
  for (const { tile, from, to, count, size } of VEINS) {
    for (let i = Math.round(count * width * height / (WIDTH * HEIGHT)); i > 0; i--) {
      let x = Math.floor(random() * width);
      let y = Math.floor(ground[x] + (from + random() * (to - from)) * (height - ground[x]));
      for (let j = 0; j < size; j++) {
        if (world.has(x, y) && [EARTH, STONE].includes(world.get(x, y))) {
          world.set(x, y, tile);
        }
        const way = random() < 0.5 ? -1 : 1;
        if (random() < 0.5) {
          x += way;
        } else {
          y += way;
        }
      }
    }
  }
}

function plant (world: World, random: Random): void {
  const between = (least: number, most: number): number => least + Math.floor(random() * (most - least + 1));
  for (let x = between(2, 6); x < world.width; x += between(3, 10)) {
    const top = world.ground[x] - between(3, 6);
    for (let y = world.ground[x] - 1; y >= Math.max(0, top); y--) {
      world.set(x, y, TRUNK);
    }
  }
}

/** Puts the relic near the bottom of a column, shut in with granite so that it takes the best pickaxe */
export function bury (world: World, x: number): void {
  const y = world.height - 3;
  for (let down = y - 1; down <= y + 1; down++) {
    for (let across = x - 1; across <= x + 1; across++) {
      if (world.has(across, down)) {
        world.set(across, down, GRANITE);
      }
    }
  }
  world.set(x, y, RELIC);
}
