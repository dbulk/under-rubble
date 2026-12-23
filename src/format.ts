import { CREATURES, MOST, PAUSE, SCARED, type SavedCreatures } from './creatures.ts';
import { HEALTH } from './falls.ts';
import type { Game } from './game.ts';
import type { Carried, ItemName } from './items.ts';
import type { Order } from './jobs.ts';
import { seeded, type Seeded } from './random.ts';
import { TILES } from './tiles.ts';
import { Water } from './water.ts';
import { World, bury, type Point } from './world.ts';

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
  readonly won?: boolean
  /** Not in older saves, which are at full health */
  readonly health?: number
  /** Tiles fallen so far, if it was saved in mid-fall */
  readonly fallen?: number
  /** See Game.relicRow */
  readonly relicRow?: number
  /** Seconds of play. This and the next aren't in older saves. */
  readonly clock?: number
  /** Where the random numbers have got to */
  readonly random?: number
  /** Not in older saves, which start with none */
  readonly creatures?: SavedCreatures
  readonly jobs: readonly Order[]
}

/** The whole world, so that a new generator doesn't change old ones. A job half done starts over. */
export function pack (game: Game, random: Seeded): Save {
  const { world: { width, height, tiles, ground, built, water }, x, y, carried, holding, won, health, fallen, relicRow, clock, jobs } = game;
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
    won,
    health,
    fallen,
    relicRow,
    clock,
    random: random.state | 0,
    creatures: game.creatures.save(),
    jobs: jobs.map(({ kind, item, x, y }) => ({ kind, item, x, y }))
  };
}

/** Whether it's missing, or a whole number in range */
const optionalWhole = (value: unknown, least: number, most: number): boolean =>
  value === undefined || Number.isInteger(value) && (value as number) >= least && (value as number) <= most;

const between = (value: unknown, least: number, most: number): boolean => typeof value === 'number' && value >= least && value <= most;

/** Whether they could be this world's, and none is inside anything */
function creaturesFit (world: World, saved: SavedCreatures): boolean {
  const creatures = saved as Partial<SavedCreatures> | null;
  const open = (at: Point | null | undefined): at is Point =>
    Number.isInteger(at?.x) && Number.isInteger(at?.y) && !world.solid(at?.x as number, at?.y as number);
  return Number.isInteger(creatures?.random) && between(creatures?.pause, 0, PAUSE) &&
    Array.isArray(creatures?.list) && creatures.list.length <= MOST &&
    (creatures.list as Array<Partial<SavedCreatures['list'][number]> | null>).every((creature) => {
      const walk = creature?.walk;
      return Object.keys(CREATURES).includes(creature?.kind as string) && typeof creature?.hunting === 'boolean' &&
        Number.isFinite(creature.wait) && between(creature.scared, 0, SCARED) &&
        open(walk) && open(walk.from) && Math.abs(walk.x - walk.from.x) <= 1 && Math.abs(walk.y - walk.from.y) <= 1 &&
        Number.isInteger(walk.fallen) && between(walk.fallen, 0, world.height) && between(walk.seconds, 0, 10) && between(walk.elapsed, 0, walk.seconds);
    });
}

/** A save with its world and random numbers made from it, and what older ones don't have filled in. Undefined if it can't be read. */
export function unpack (data: unknown): { save: Save, world: World, random: Seeded } | undefined {
  const save = data as Save | null | undefined;
  if (save?.version !== VERSION || !(save.tiles instanceof Uint8Array) || save.tiles.length !== save.width * save.height ||
    save.tiles.some((tile) => tile >= TILES.length) || !(save.ground instanceof Uint8Array) || save.ground.length !== save.width ||
    save.built !== undefined && (!(save.built instanceof Uint8Array) || save.built.length !== save.tiles.length) ||
    save.clock !== undefined && !(Number.isFinite(save.clock) && save.clock >= 0) ||
    save.random !== undefined && save.random !== (save.random | 0) ||
    !optionalWhole(save.health, 1, HEALTH) || !optionalWhole(save.fallen, 0, save.height) || !optionalWhole(save.relicRow, 0, save.height - 1)) {
    return undefined;
  }
  const world = new World(save.width, save.height, save.tiles.slice(), save.ground.slice(), save.built?.slice());
  if (save.built === undefined) {
    world.guessBuilt();
  }
  if (world.solid(save.x, save.y) || save.water !== undefined && !Water.fits(world, save.water) ||
    save.creatures !== undefined && !creaturesFit(world, save.creatures)) {
    return undefined;
  }
  if (save.water !== undefined) {
    world.water.load(save.water);
  }
  if (save.carried.relic === undefined) { // from before there was one
    const middle = Math.floor(world.width / 2);
    bury(world, Math.abs(save.x - middle) > 2 ? middle : middle + 5);
  }
  // An older save gets a state made from its tiles, so it's the same each time it's loaded
  const state = save.random ?? save.tiles.reduce((hash, tile) => Math.imul(hash ^ tile, 16777619), save.x);
  return { save, world, random: seeded(state) };
}
