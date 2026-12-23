import { Paths, moves } from './paths.ts';
import { seeded } from './random.ts';
import { AIR, EARTH, TILES } from './tiles.ts';
import { World, generate, type Point } from './world.ts';

const WALK = 0.13; // seconds a tile
const FALL = 0.05;
const PLACE = 0.15;
const VERSION = 2; // of the save

export type GameEvent = 'dug' | 'placed';
type Kind = 'dig' | 'place' | 'walk';

export interface Job extends Point {
  readonly kind: Kind
  /** Whether there was no way to do it when last tried. It waits for the world to change. */
  blocked: boolean
}

interface Action {
  /** The job being worked on, or undefined for a move */
  readonly job?: Job
  readonly seconds: number
  elapsed: number
}

export interface Save {
  readonly version: number
  readonly width: number
  readonly height: number
  readonly tiles: Uint8Array
  readonly ground: Uint8Array
  readonly x: number
  readonly y: number
  readonly earth: number
  readonly jobs: ReadonlyArray<Point & { readonly kind: Kind }>
}

/** The rules: someone who walks, digs and builds, a job at a time. Time is in seconds, and only passes in step(). */
export class Game {
  readonly world: World;
  /** The tile the digger is in, or is moving into */
  x: number;
  y: number;
  /** How much is carried */
  earth = 0;
  jobs: Job[] = [];
  private from: Point; // the tile being moved out of
  private action: Action | undefined;
  private stuck = false; // no job can be done until something changes

  constructor (world: World, start: Point) {
    this.world = world;
    this.x = start.x;
    this.y = start.y;
    this.from = start;
  }

  static create (seed: number): Game {
    const world = generate(seeded(seed));
    return new Game(world, world.landing(Math.floor(world.width / 2), 0));
  }

  /** The game in a save, or undefined if it can't be read */
  static restore (data: unknown): Game | undefined {
    const save = data as Save | null | undefined;
    if (save?.version !== VERSION || !(save.tiles instanceof Uint8Array) || save.tiles.length !== save.width * save.height ||
      save.tiles.some((tile) => tile >= TILES.length) || !(save.ground instanceof Uint8Array) || save.ground.length !== save.width) {
      return undefined;
    }
    const world = new World(save.width, save.height, save.tiles.slice(), save.ground.slice());
    if (world.solid(save.x, save.y)) {
      return undefined;
    }
    const game = new Game(world, { x: save.x, y: save.y });
    game.earth = save.earth;
    game.jobs = save.jobs.map(({ kind, x, y }) => ({ kind, x, y, blocked: false }));
    return game;
  }

  /** The whole world, so that a new generator doesn't change old ones. A job half done starts over. */
  save (): Save {
    const { world: { width, height, tiles, ground }, x, y, earth } = this;
    return { version: VERSION, width, height, tiles: tiles.slice(), ground: ground.slice(), x, y, earth, jobs: this.jobs.map(({ kind, x, y }) => ({ kind, x, y })) };
  }

  /** Where to draw the digger, between tiles while moving */
  get position (): Point {
    const { action, from, x, y } = this;
    const part = action === undefined || action.job !== undefined ? 1 : action.elapsed / action.seconds;
    return { x: from.x + (x - from.x) * part, y: from.y + (y - from.y) * part };
  }

  /** The job being worked on, and how much of it is done, from 0 to 1 */
  get work (): { job: Job, done: number } | undefined {
    const { action } = this;
    return action?.job && { job: action.job, done: action.elapsed / action.seconds };
  }

  /** Digs earth and fills gaps, or walks there if there's nothing to fill it with. A tile with a job loses it instead. */
  tap (x: number, y: number): void {
    if (!this.world.has(x, y)) {
      return;
    }
    const job = this.jobs.find((job) => job.x === x && job.y === y);
    if (job !== undefined) {
      this.remove(job);
    } else if (this.world.solid(x, y)) {
      this.add('dig', x, y);
    } else if (this.spare > 0 && this.held(x, y)) {
      this.add('place', x, y);
    } else {
      const { x: across, y: down } = this.world.landing(x, y);
      this.add('walk', across, down);
    }
  }

  /**
   * The same orders for the tile beside the digger, for keys: walks along or up a step, and digs what's in the way.
   * Up with nothing overhead builds underfoot. Ignored while there are jobs to do.
   */
  nudge (dx: number, dy: number, dig = false): void {
    if (this.jobs.some(({ blocked }) => !blocked)) {
      return;
    }
    const { world, x, y } = this;
    const [across, down] = [x + dx, y + dy];
    const step = dx === 0 || dig && world.solid(across, y) ? undefined : moves(world, x, y).find((to) => to.x === across);
    if (step !== undefined) {
      this.add('walk', step.x, step.y);
    } else if (world.solid(across, down)) {
      if (world.has(across, down)) {
        this.add('dig', across, down);
      }
    } else if (dy < 0 && this.earth > 0) {
      this.add('place', x, y);
    }
  }

  step (dt: number): GameEvent[] {
    if (this.action === undefined) {
      this.begin();
    }
    const { action } = this;
    if (action === undefined) {
      return [];
    }
    action.elapsed += dt;
    if (action.elapsed < action.seconds) {
      return [];
    }
    this.action = undefined;
    this.from = { x: this.x, y: this.y };
    return action.job === undefined ? [] : [this.finish(action.job)];
  }

  /** What will be carried once every job is done */
  private get spare (): number {
    return this.jobs.reduce((sum, { kind }) => sum + (kind === 'dig' ? 1 : kind === 'place' ? -1 : 0), this.earth);
  }

  private add (kind: Kind, x: number, y: number): void {
    const others = this.jobs.filter((job) => job.x !== x || job.y !== y);
    this.jobs = [...others, { kind, x, y, blocked: false }];
    this.stuck = false;
  }

  private remove (job: Job): void {
    this.jobs = this.jobs.filter((other) => other !== job);
    if (this.action?.job === job) {
      this.action = undefined;
    }
  }

  /** Falls, or starts on the first job that can be done, or takes a step towards it */
  private begin (): void {
    const { world, x, y } = this;
    if (!world.solid(x, y + 1)) {
      this.move({ x, y: y + 1 }, FALL);
      return;
    }
    if (this.jobs.length === 0 || this.stuck) {
      return;
    }
    const paths = new Paths(world, { x, y });
    for (const job of [...this.jobs]) {
      const place = this.nearest(job, paths);
      job.blocked = place === undefined;
      if (place === undefined) {
        if (job.kind === 'walk') {
          this.remove(job);
        }
        continue;
      }
      const next = paths.first(place.x, place.y);
      if (job.kind === 'walk' && (next === undefined || next.x === place.x && next.y === place.y)) {
        this.remove(job); // as good as there, so the next key counts
      }
      if (next !== undefined) {
        this.move(next, WALK);
        return;
      }
      if (job.kind !== 'walk') {
        this.action = { job, seconds: job.kind === 'dig' ? TILES[world.get(job.x, job.y)].seconds : PLACE, elapsed: 0 };
        return;
      }
    }
    this.stuck = true;
  }

  private move (to: Point, seconds: number): void {
    this.from = { x: this.x, y: this.y };
    this.x = to.x;
    this.y = to.y;
    this.action = { seconds, elapsed: 0 };
  }

  private finish (job: Job): GameEvent {
    const { world } = this;
    const { kind, x, y } = job;
    this.remove(job);
    this.stuck = false;
    if (kind === 'dig') {
      world.set(x, y, AIR);
      this.earth++;
      return 'dug';
    }
    world.set(x, y, EARTH);
    this.earth--;
    if (x === this.x && y === this.y) { // built underfoot
      this.y--;
      this.from = { x: this.x, y: this.y };
    }
    return 'placed';
  }

  /** The closest place to do a job from */
  private nearest (job: Job, paths: Paths): Point | undefined {
    if (job.kind === 'walk') {
      return paths.distance(job.x, job.y) < Infinity ? job : undefined;
    }
    if (job.kind === 'place' && (this.earth === 0 || !this.held(job.x, job.y))) {
      return undefined;
    }
    let nearest: Point | undefined;
    let least = Infinity;
    for (let y = job.y - 1; y <= job.y + 1; y++) {
      for (let x = job.x - 1; x <= job.x + 1; x++) {
        const distance = paths.distance(x, y);
        if (distance < least && this.reaches(x, y, job)) {
          nearest = { x, y };
          least = distance;
        }
      }
    }
    return nearest;
  }

  /** Whether a job next to this tile can be done standing in it. Not around a corner that's closed on both sides. */
  private reaches (x: number, y: number, job: Job): boolean {
    const { world } = this;
    if (!world.solid(x, y + 1)) {
      return false; // falling
    }
    if (x === job.x && y === job.y) {
      return !world.solid(x, y - 1); // room to stand on what's built
    }
    return x === job.x || y === job.y || !world.solid(x, job.y) || !world.solid(job.x, y);
  }

  /** Whether earth put here would have something to hold on to */
  private held (x: number, y: number): boolean {
    const { world } = this;
    return world.solid(x, y + 1) || world.solid(x - 1, y) || world.solid(x + 1, y) || world.solid(x, y - 1);
  }
}
