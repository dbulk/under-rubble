import { damage, drop } from './falls.ts';
import type { Light } from './light.ts';
import { moves } from './paths.ts';
import type { Seeded } from './random.ts';
import { Walker, type Walk } from './walker.ts';
import type { Point, World } from './world.ts';

export type CreatureName = 'lurker';

export interface Kind {
  /** Health taken by its touch */
  readonly harm: number
  /** How many times slower than the digger it walks */
  readonly pace: number
  /** How long it takes to drive off with bare hands */
  readonly seconds: number
}

/** Every kind of creature. Saves use the names, so never change one. */
export const CREATURES: Readonly<Record<CreatureName, Kind>> = {
  lurker: { harm: 2, pace: 2, seconds: 0.3 }
};

export const MOST = 3; // at once
export const SHY = 4; // the level of light they keep out of, which is less than the sky at night
export const PAUSE = 2.5; // seconds from one touch to the next, whichever creature it's from
export const SCARED = 20; // seconds that one stays away once driven off
export const NOTICE = 16; // tiles from the digger that one starts to come
const TOUCH = 1.05; // tiles, so side by side, or one over the other
const ARRIVE = 3; // seconds between tries at adding one
const NEAREST = 14; // tiles from the digger that one can turn up
const FARTHEST = 24;
const LEAVES = 36; // and that it's forgotten at
const SEARCH = 400; // tiles looked at to find a way, at most
export const REST = 1.5; // seconds, at most

export interface Creature {
  readonly kind: CreatureName
  readonly walker: Walker
  /** Seconds until it next decides where to go */
  wait: number
  /** Seconds left of keeping away */
  scared: number
  /** Whether it's on its way to the digger */
  hunting: boolean
}

/** What a save has of them, with moves half made, so that they go on just as they would have */
export interface SavedCreatures {
  readonly random: number
  readonly pause: number
  readonly list: ReadonlyArray<{ readonly kind: CreatureName, readonly walk: Walk, readonly wait: number, readonly scared: number, readonly hunting: boolean }>
}

/** What happened: one has set off for the digger, or touched them, which takes this much health */
export interface Met {
  readonly stirs: boolean
  readonly harm: number
}

const apart = (a: Point, b: Point): number => Math.hypot(a.x - b.x, a.y - b.y);

/** Whether there's nothing solid on the line between two tiles */
export function clear (world: World, a: Point, b: Point): boolean {
  const steps = Math.max(Math.abs(a.x - b.x), Math.abs(a.y - b.y));
  return Array.from({ length: steps }, (_, i) => i / steps).every((part) =>
    !world.solid(Math.round(a.x + (b.x - a.x) * part), Math.round(a.y + (b.y - a.y) * part)));
}

/**
 * What lives in the dark underground. They have random numbers of their own, so they don't change what else happens in a world.
 * They walk and fall as the digger does, but never choose a fall that hurts. One that has such a fall anyway, or is built on, is gone.
 */
export class Creatures {
  list: Creature[] = [];
  private readonly world: World;
  private readonly random: Seeded;
  private readonly light: () => Light;
  private pause = 0; // seconds until the digger can be touched again

  /** The light is only asked for when it's needed, as it may have to be worked out */
  constructor (world: World, random: Seeded, light: () => Light) {
    this.world = world;
    this.random = random;
    this.light = light;
  }

  save (): SavedCreatures {
    return {
      random: this.random.state | 0,
      pause: this.pause,
      list: this.list.map(({ kind, walker, wait, scared, hunting }) => ({ kind, walk: walker.save(), wait, scared, hunting }))
    };
  }

  load ({ random, pause, list }: SavedCreatures): void {
    this.random.state = random;
    this.pause = pause;
    this.list = list.map(({ walk, ...rest }) => {
      const creature = this.make(rest.kind, walk);
      creature.walker.load(walk);
      return Object.assign(creature, rest);
    });
  }

  add (kind: CreatureName, at: Point): Creature {
    const creature = this.make(kind, at);
    this.list.push(creature);
    return creature;
  }

  /** Makes one keep away for a while */
  scare (creature: Creature): void {
    creature.scared = SCARED;
    creature.wait = 0;
    creature.hunting = false;
  }

  /** Moves them all on, as the clock goes from one time to another. The one being driven off, if there is one, does no harm. */
  step (from: number, to: number, digger: Walker, driven?: Creature): Met {
    const dt = to - from;
    this.pause = Math.max(0, this.pause - dt);
    const hunting = this.list.filter((creature) => creature.hunting);
    this.list = this.list.filter((creature) => this.move(creature, dt, digger));
    for (let tick = Math.floor(from / ARRIVE) + 1; tick <= Math.floor(to / ARRIVE); tick++) {
      this.arrive(digger);
    }
    const stirs = this.list.some((creature) => creature.hunting && !hunting.includes(creature));
    const touching = this.pause > 0 ? undefined : this.list.find((creature) => creature !== driven && this.touches(creature, digger));
    if (touching === undefined) {
      return { stirs, harm: 0 };
    }
    this.pause = PAUSE;
    return { stirs, harm: CREATURES[touching.kind].harm };
  }

  private make (kind: CreatureName, at: Point): Creature {
    return { kind, walker: new Walker(this.world, at, CREATURES[kind].pace), wait: 0, scared: 0, hunting: false };
  }

  private dark (x: number, y: number): boolean {
    return this.world.underground(x, y) && this.light().get(x, y) < SHY;
  }

  /** One in the light, or driven off, does no harm */
  private touches ({ walker, scared }: Creature, digger: Walker): boolean {
    return scared === 0 && apart(walker.position, digger.position) <= TOUCH && this.dark(walker.x, walker.y);
  }

  /** Tries one place around the digger, out of their sight */
  private arrive (digger: Walker): void {
    const { world, random } = this;
    const angle = random() * Math.PI * 2;
    const distance = NEAREST + random() * (FARTHEST - NEAREST);
    const [x, y] = [Math.round(digger.x + Math.cos(angle) * distance), Math.round(digger.y + Math.sin(angle) * distance)];
    if (this.list.length >= MOST || world.solid(x, y)) {
      return;
    }
    const at = world.landing(x, y);
    if (apart(at, digger) >= NEAREST && !world.water.deep(at.x, at.y) && this.dark(at.x, at.y) && !clear(world, at, digger)) {
      this.add('lurker', at);
    }
  }

  /** Returns whether it's still there */
  private move (creature: Creature, dt: number, digger: Walker): boolean {
    const { world } = this;
    const { walker } = creature;
    creature.scared = Math.max(0, creature.scared - dt);
    if (world.solid(walker.x, walker.y)) {
      return false;
    }
    if (world.solid(walker.from.x, walker.from.y)) {
      walker.put(walker); // built on just behind it
    }
    if (walker.moving) {
      walker.advance(dt);
      return true;
    }
    if (walker.fall()) {
      return true;
    }
    if (damage(walker.land()) > 0) {
      return false;
    }
    creature.wait -= dt;
    return creature.wait > 0 || this.decide(creature, digger);
  }

  /** Takes a step, or rests. Returns false if it leaves for good, being too far away or in the light with no way out. */
  private decide (creature: Creature, digger: Walker): boolean {
    const { walker } = creature;
    const distance = apart(walker, digger);
    creature.wait = 0;
    if (distance > LEAVES) {
      return false;
    }
    if (!this.dark(walker.x, walker.y)) {
      creature.hunting = false;
      return this.go(walker, true, (ways) => ways.find(({ x, y }) => this.dark(x, y)));
    }
    if (creature.scared > 0) {
      const away = this.go(walker, false, (ways) => ways.reduce((best, way) => apart(way, digger) > apart(best, digger) ? way : best));
      creature.wait = away ? 0 : REST * this.random();
      return true;
    }
    if (distance <= TOUCH) {
      creature.hunting = true;
      return true;
    }
    creature.hunting = distance <= NOTICE && this.go(walker, false, (ways) => ways.find((way) => apart(way, digger) <= TOUCH));
    if (!creature.hunting) {
      this.wander(creature);
    }
    return true;
  }

  private wander (creature: Creature): void {
    const { walker } = creature;
    const ways = moves(this.world, walker.x, walker.y).filter((to) => this.enters(to));
    if (ways.length === 0 || this.random() < 0.4) {
      creature.wait = REST * this.random();
    } else {
      walker.walk(ways[Math.floor(this.random() * ways.length)]);
    }
  }

  /** Whether one would go into a tile, and on down if there's nothing to stand on: not to be hurt, nor into light unless it's in it already */
  private enters (to: Point, lit = false): boolean {
    const { x, y } = this.world.landing(to.x, to.y);
    return drop(this.world, to.x, to.y) === 0 &&
      (lit || Array.from({ length: y - to.y + 1 }, (_, i) => to.y + i).every((down) => this.dark(x, down)));
  }

  /** Takes the first step to one of the places there's a way to, which are given nearest first. Returns whether there was one to go to. */
  private go (walker: Walker, lit: boolean, choose: (ways: Point[]) => Point | undefined): boolean {
    const { width } = this.world;
    const start = walker.y * width + walker.x;
    const point = (place: number): Point => ({ x: place % width, y: Math.floor(place / width) });
    const from = new Map([[start, start]]);
    for (const place of from.keys()) { // it grows as it goes
      if (from.size >= SEARCH) {
        break;
      }
      const { x, y } = point(place);
      for (const to of moves(this.world, x, y)) {
        const next = to.y * width + to.x;
        if (!from.has(next) && this.enters(to, lit)) {
          from.set(next, place);
        }
      }
    }
    const chosen = choose([...from.keys()].map(point));
    let place = chosen === undefined ? start : chosen.y * width + chosen.x;
    if (place === start) {
      return false;
    }
    for (let before = from.get(place); before !== undefined && before !== start; before = from.get(place)) {
      place = before;
    }
    walker.walk(point(place));
    return true;
  }
}
