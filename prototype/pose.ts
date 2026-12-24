// What the digger is doing and which way they face, for drawing. No DOM, so it can be tested. None of it is saved.
import type { Game } from './game.ts';
import { ITEMS, ITEM_NAMES, type ItemName } from './items.ts';
import type { Point } from './world.ts';

export type Doing = 'stand' | 'walk' | 'climb' | 'fall' | 'dig' | 'build' | 'drive';

export interface Pose {
  readonly doing: Doing
  /** 1 to the right, or -1 to the left */
  readonly facing: 1 | -1
  /** The way to what's being dug, built or driven off, each from -1 to 1 */
  readonly aim: Point
  /** Which drawing of those there are for what they're doing */
  readonly frame: number
  /** The best pickaxe carried */
  readonly pick: ItemName | undefined
  /** When, by the game's clock */
  readonly clock: number
}

const PAUSE = 0.03; // seconds between one move and the next that don't show as standing
const SWING = [0, 1, 2, 2]; // the frames of a swing of the pickaxe, which stays a moment where it strikes
const SWINGS = 10; // of those a second
const WAVES = 8; // and frames a second of driving something off
const STILL: Readonly<Record<Doing, number>> = { stand: 0, walk: 0, climb: 0, fall: 0, dig: 2, build: 1, drive: 1 };

/** The pose now, given the one before, which says which way they were facing. Still is for one drawing of each, with nothing cycling. */
export function pose (game: Game, before?: Pose, still = false): Pose {
  const { x, y, from, position, work, driving, world, clock } = game;
  const moving = position.x !== x || position.y !== y;
  const best = ITEM_NAMES.find((item) => ITEMS[item].pick?.power === game.pick.power);
  let doing: Doing = 'stand';
  let aim = { x: 0, y: 0 };
  const towards = (to: Point): Point => ({ x: Math.sign(to.x - x), y: Math.sign(to.y - y) });
  if (moving ? x === from.x && y > from.y && !world.stands(from.x, from.y) : !world.stands(x, y)) {
    doing = 'fall';
  } else if (moving) {
    doing = x === from.x ? 'climb' : 'walk';
    aim = { x: Math.sign(x - from.x), y: Math.sign(y - from.y) };
  } else if (driving !== undefined) {
    doing = 'drive';
    aim = towards(driving.creature.walker);
  } else if (work !== undefined) {
    doing = work.job.kind === 'place' ? 'build' : 'dig';
    aim = towards(work.at);
  } else if (before !== undefined && before.doing !== 'stand' && clock - before.clock < PAUSE) {
    return { ...before, pick: best };
  }
  const facing = aim.x === 0 ? before?.facing ?? 1 : aim.x > 0 ? 1 : -1;
  // By how far they've got, so a step runs on from one tile to the next
  const steps = (along: number): number => Math.floor(along * 2);
  const frames: Readonly<Record<Doing, () => number>> = {
    stand: () => 0,
    walk: () => ((steps(position.x * facing) % 4) + 4) % 4,
    climb: () => steps(position.y) % 2,
    fall: () => 0,
    dig: () => SWING[Math.floor(clock * SWINGS) % SWING.length],
    build: () => (work?.done ?? 0) < 0.5 ? 0 : 1,
    drive: () => Math.floor(clock * WAVES) % 2
  };
  return { doing, facing, aim, frame: still ? STILL[doing] : frames[doing](), pick: best, clock };
}
