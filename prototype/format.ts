import { CREATURES, MOST, PAUSE, REST, SCARED, type SavedCreatures } from './creatures.ts';
import { HEALTH } from './falls.ts';
import type { Game } from './game.ts';
import { ITEMS, ITEM_NAMES, type Carried, type ItemName } from './items.ts';
import type { Order } from './jobs.ts';
import { seeded, type Seeded } from './random.ts';
import { GRANITE, TILES, UNUSED } from './tiles.ts';
import type { Walk } from './walker.ts';
import { FULL } from './water.ts';
import { World, type Point } from './world.ts';

const VERSION = 3;

/** What a saved game looks like. Where it's kept is up to saves.ts. */
export interface Save {
  readonly version: number
  readonly width: number
  readonly height: number
  readonly tiles: Uint8Array
  readonly ground: Uint8Array
  /** Not in the oldest saves */
  readonly built?: Uint8Array
  /** How much water is in each tile. Not in older saves, which are dry. */
  readonly water?: Uint8Array
  readonly x: number
  readonly y: number
  readonly carried: Readonly<Partial<Carried>>
  readonly holding?: ItemName
  /** Not in older saves, which are at full health */
  readonly health?: number
  /** Tiles fallen so far, if it was saved in mid-fall */
  readonly fallen?: number
  /** Seconds of play. This and the next aren't in older saves. */
  readonly clock?: number
  /** Where the random numbers have got to */
  readonly random?: number
  /** Not in older saves, which start with none */
  readonly creatures?: SavedCreatures
  readonly jobs: readonly Order[]
}

/** A save as unpack() leaves it, with all that goes into a game */
type Unpacked = Required<Pick<Save, 'x' | 'y' | 'health' | 'fallen' | 'clock' | 'creatures' | 'jobs'>> &
  { readonly carried: Carried, readonly holding: ItemName | undefined };

/** The whole world, so that a new generator doesn't change old ones. A job half done starts over. */
export function pack (game: Game, random: Seeded): Save {
  const { world: { width, height, tiles, ground, built, water }, x, y, carried, holding, health, fallen, clock, jobs } = game;
  return {
    version: VERSION,
    width,
    height,
    tiles: tiles.slice(),
    ground: ground.slice(),
    built: built.slice(),
    water: water.levels.slice(),
    x,
    y,
    carried: { ...carried },
    holding,
    health,
    fallen,
    clock,
    random: random.state | 0,
    creatures: game.creatures.save(),
    jobs: jobs.map(({ kind, item, x, y }) => ({ kind, item, x, y }))
  };
}

const LATEST = 1e9; // seconds of play, which is decades, and still counts exactly
const WALKING = 10; // seconds that one move can take, at most

// A save can have anything in it. What the world can't do without is refused, and the rest is repaired or dropped.

/** The fields of something that may not have any */
const fields = <T>(value: unknown): Partial<Record<keyof T, unknown>> => value ?? {};

const list = (value: unknown): unknown[] => Array.isArray(value) ? value : [];

/** A number brought into range, or what a new or older save gets for what isn't a number */
const within = (value: unknown, least: number, most: number, otherwise: number): number =>
  typeof value === 'number' && !Number.isNaN(value) ? Math.min(most, Math.max(least, value)) : otherwise;

const whole = (value: unknown, least: number, most: number, otherwise: number): number => Math.round(within(value, least, most, otherwise));

const named = <T extends string>(table: Readonly<Record<T, unknown>>, name: unknown): name is T => Object.keys(table).includes(name as string);

const places = (item: unknown): item is ItemName => named(ITEMS, item) && ITEMS[item].places !== undefined;

/** A place in the world, or undefined */
function inside (world: World, value: unknown): Point | undefined {
  const { x, y } = fields<Point>(value);
  return Number.isInteger(x) && Number.isInteger(y) && world.has(x as number, y as number) ? { x: x as number, y: y as number } : undefined;
}

/** A place with room for someone, or undefined */
function open (world: World, value: unknown): Point | undefined {
  const at = inside(world, value);
  return at && !world.solid(at.x, at.y) ? at : undefined;
}

/** The job, or none if it makes no sense */
function order (world: World, saved: unknown): Order[] {
  const { kind, item } = fields<Order>(saved);
  const at = inside(world, saved);
  if (at === undefined) {
    return [];
  }
  if (kind === 'place') {
    return places(item) ? [{ kind, item, ...at }] : [];
  }
  return kind === 'dig' || kind === 'walk' ? [{ kind, ...at }] : [];
}

/** The creature, or none if it's of no known kind or couldn't be where it is */
function creature (world: World, saved: unknown): SavedCreatures['list'][number][] {
  const { kind, walk, wait, scared, hunting } = fields<SavedCreatures['list'][number]>(saved);
  const { from, fallen, seconds, elapsed } = fields<Walk>(walk);
  const [to, before] = [open(world, walk), open(world, from)];
  if (!named(CREATURES, kind) || !to || !before || Math.abs(to.x - before.x) > 1 || Math.abs(to.y - before.y) > 1) {
    return [];
  }
  const lasts = within(seconds, 0, WALKING, 0);
  return [{
    kind,
    walk: { ...to, from: before, fallen: whole(fallen, 0, world.height, 0), seconds: lasts, elapsed: within(elapsed, 0, lasts, 0) },
    wait: within(wait, 0, REST, 0),
    scared: within(scared, 0, SCARED, 0),
    hunting: hunting === true
  }];
}

/** A save made safe to use, with its world and random numbers, and what older ones don't have filled in. Undefined if it can't be read. */
export function unpack (data: unknown): { save: Unpacked, world: World, random: Seeded } | undefined {
  const save = fields<Save>(data);
  const { width, height, ground } = save;
  if (save.version !== VERSION || !Number.isInteger(width) || !Number.isInteger(height) || (width as number) < 1 || (height as number) < 1 ||
    !(save.tiles instanceof Uint8Array) || save.tiles.length !== (width as number) * (height as number) ||
    save.tiles.some((tile) => tile >= TILES.length) || !(ground instanceof Uint8Array) || ground.length !== width) {
    return undefined;
  }
  // What's left of the relic in an older save is granite
  const tiles = save.tiles.map((tile) => tile === UNUSED ? GRANITE : tile);
  const sized = (value: unknown): value is Uint8Array => value instanceof Uint8Array && value.length === tiles.length;
  const built = sized(save.built) ? save.built.map((mark) => Math.min(mark, 1)) : undefined;
  const world = new World(width as number, height as number, tiles, ground.slice(), built);
  if (built === undefined) {
    world.guessBuilt();
  }
  const start = open(world, save);
  if (start === undefined) {
    return undefined;
  }
  if (sized(save.water)) {
    world.water.load(save.water.map((level, place) => world.solid(place % world.width, Math.floor(place / world.width)) ? 0 : Math.min(level, FULL)));
  }
  // An older save gets a state made from its tiles, so it's the same each time it's loaded
  const hash = save.tiles.reduce((sum, tile) => Math.imul(sum ^ tile, 16777619), start.x);
  const state = whole(save.random, -(2 ** 31), 2 ** 31 - 1, hash);
  const creatures = fields<SavedCreatures>(save.creatures);
  const carried = fields<Carried>(save.carried);
  return {
    save: {
      ...start,
      // Only what there is now, so none of the relic
      carried: Object.fromEntries(ITEM_NAMES.map((name) => [name, whole(carried[name], 0, Number.MAX_SAFE_INTEGER, 0)])) as Carried,
      holding: places(save.holding) ? save.holding : undefined,
      health: whole(save.health, 1, HEALTH, HEALTH),
      fallen: whole(save.fallen, 0, world.height, 0),
      clock: within(save.clock, 0, LATEST, 0),
      creatures: {
        random: whole(creatures.random, -(2 ** 31), 2 ** 31 - 1, ~state),
        pause: within(creatures.pause, 0, PAUSE, 0),
        list: list(creatures.list).flatMap((saved) => creature(world, saved)).slice(0, MOST)
      },
      jobs: list(save.jobs).flatMap((saved) => order(world, saved))
    },
    world,
    random: seeded(state)
  };
}
