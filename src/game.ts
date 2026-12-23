import { ITEMS, ITEM_NAMES, nothing, type Carried, type ItemName } from './items.ts';
import { Paths, moves } from './paths.ts';
import { seeded } from './random.ts';
import type { Recipe } from './recipes.ts';
import { AIR, TILES } from './tiles.ts';
import { World, bury, generate, type Point } from './world.ts';

const WALK = 0.13; // seconds a tile
const FALL = 0.05;
const PLACE = 0.15;
const HANDS = { power: 0, speed: 1 };
const VERSION = 3; // of the save

/** Lost is when there's no way to where it was to walk, found is digging up the relic, and won is bringing it to the surface */
export type GameEvent = 'dug' | 'placed' | 'lost' | 'found' | 'won';
type Kind = 'dig' | 'place' | 'walk';

interface Order extends Point {
  readonly kind: Kind
  /** What to build with, when placing */
  readonly item?: ItemName
}

export interface Job extends Order {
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
  readonly carried: Readonly<Partial<Carried>>
  readonly holding?: ItemName
  readonly won?: boolean
  readonly jobs: readonly Order[]
}

/** The rules: someone who walks, digs and builds, a job at a time. Time is in seconds, and only passes in step(). */
export class Game {
  readonly world: World;
  /** The tile the digger is in, or is moving into */
  x: number;
  y: number;
  readonly carried = nothing();
  /** What taps build with, or undefined for bare hands, which only dig and walk */
  holding: ItemName | undefined;
  /** Whether the relic has been brought up. The game goes on after. */
  won = false;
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
    Object.assign(game.carried, save.carried);
    game.holding = save.holding;
    game.won = save.won === true;
    if (save.carried.relic === undefined) { // from before there was one
      const middle = Math.floor(world.width / 2);
      bury(world, Math.abs(game.x - middle) > 2 ? middle : middle + 5);
    }
    game.jobs = save.jobs.map((order) => ({ ...order, blocked: false }));
    return game;
  }

  /** The whole world, so that a new generator doesn't change old ones. A job half done starts over. */
  save (): Save {
    const { world: { width, height, tiles, ground }, x, y, carried, holding, won } = this;
    return {
      version: VERSION,
      width,
      height,
      tiles: tiles.slice(),
      ground: ground.slice(),
      x,
      y,
      carried: { ...carried },
      holding,
      won,
      jobs: this.jobs.map(({ kind, item, x, y }) => ({ kind, item, x, y }))
    };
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

  /** What the best pickaxe carried can do */
  get pick (): { readonly power: number, readonly speed: number } {
    return ITEM_NAMES.reduce((best, item) => {
      const { pick } = ITEMS[item];
      return this.carried[item] > 0 && pick !== undefined && pick.power > best.power ? pick : best;
    }, HANDS);
  }

  /** The pickaxe it would take to dig here, or undefined if what's carried will do */
  missing (x: number, y: number): ItemName | undefined {
    const hardness = this.world.has(x, y) ? TILES[this.world.get(x, y)].hardness : 0;
    return hardness <= this.pick.power ? undefined : ITEM_NAMES.find((item) => (ITEMS[item].pick?.power ?? 0) >= hardness);
  }

  /** Whether it's a pickaxe no better than the one carried */
  outdone (item: ItemName): boolean {
    const { pick } = ITEMS[item];
    return pick !== undefined && pick.power <= this.pick.power;
  }

  canMake ({ makes, needs }: Recipe): boolean {
    return !this.outdone(makes) && needs.every(([item, count]) => this.carried[item] >= count);
  }

  make (recipe: Recipe): void {
    if (this.canMake(recipe)) {
      recipe.needs.forEach(([item, count]) => { this.carried[item] -= count; });
      this.carried[recipe.makes] += recipe.count;
      this.stuck = false; // it may be what a job was waiting for
    }
  }

  /**
   * Digs what's there, or fills a gap with what's held, or walks there. A tile with a job loses it instead.
   * Ladders and torches are dug like anything else.
   */
  tap (x: number, y: number): void {
    if (!this.world.has(x, y)) {
      return;
    }
    const { holding } = this;
    const job = this.jobs.find((job) => job.x === x && job.y === y);
    if (job !== undefined) {
      this.remove(job);
    } else if (this.world.get(x, y) !== AIR) {
      this.add('dig', x, y);
    } else if (holding !== undefined && this.spare(holding) > 0 && this.held(x, y, true)) {
      this.add('place', x, y, holding);
    } else {
      const { x: across, y: down } = this.world.landing(x, y);
      this.add('walk', across, down);
    }
  }

  /**
   * The same orders for the tile beside the digger, for keys: walks, climbs, and digs what's in the way if it can.
   * Up with nothing overhead cuts the tree there, or builds underfoot with what's held. With dig, ladders and torches are dug too. Ignored while there are jobs to do.
   */
  nudge (dx: number, dy: number, dig = false): void {
    if (this.jobs.some(({ blocked }) => !blocked)) {
      return;
    }
    const { world, x, y, holding } = this;
    const [across, down] = [x + dx, y + dy];
    const digs = dig && world.has(across, down) && world.get(across, down) !== AIR;
    const step = digs ? undefined : moves(world, x, y).find((to) => to.x === across && (dx !== 0 || to.y === down));
    if (step !== undefined) {
      this.add('walk', step.x, step.y);
    } else if (digs || world.solid(across, down)) {
      if (world.has(across, down) && this.missing(across, down) === undefined) {
        this.add('dig', across, down);
      }
    } else if (dy < 0 && TILES[world.get(x, y)].falls === true) {
      this.add('dig', x, y);
    } else if (dy < 0 && world.get(x, y) === AIR) {
      if (holding !== undefined && this.carried[holding] > 0) {
        this.add('place', x, y, holding);
      }
    }
  }

  step (dt: number): GameEvent[] {
    if (this.action === undefined && !this.begin()) {
      return ['lost'];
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
    const events = action.job === undefined ? [] : [this.finish(action.job)];
    if (!this.won && this.carried.relic > 0 && !this.world.underground(this.x, this.y)) {
      this.won = true;
      events.push('won');
    }
    return events;
  }

  /** How much of something will be carried once every job is done */
  private spare (item: ItemName): number {
    return this.jobs.reduce((sum, { kind, x, y, item: used }) =>
      sum + (kind === 'dig' && TILES[this.world.get(x, y)].drops === item ? 1 : kind === 'place' && used === item ? -1 : 0), this.carried[item]);
  }

  private add (kind: Kind, x: number, y: number, item?: ItemName): void {
    const others = this.jobs.filter((job) => job.x !== x || job.y !== y);
    this.jobs = [...others, { kind, x, y, item, blocked: false }];
    this.stuck = false;
  }

  private remove (job: Job): void {
    this.jobs = this.jobs.filter((other) => other !== job);
    if (this.action?.job === job) {
      this.action = undefined;
    }
  }

  /** Falls, or starts on the first job that can be done, or takes a step towards it. Returns false if it gave up on a walk. */
  private begin (): boolean {
    const { world, x, y } = this;
    if (!world.stands(x, y)) {
      this.move({ x, y: y + 1 }, FALL);
      return true;
    }
    if (this.jobs.length === 0 || this.stuck) {
      return true;
    }
    const paths = new Paths(world, { x, y });
    for (const job of [...this.jobs]) {
      const place = this.nearest(job, paths);
      job.blocked = place === undefined;
      if (place === undefined) {
        if (job.kind === 'walk') {
          this.remove(job);
          return false;
        }
        continue;
      }
      const next = paths.first(place.x, place.y);
      if (job.kind === 'walk' && (next === undefined || next.x === place.x && next.y === place.y)) {
        this.remove(job); // as good as there, so the next key counts
      }
      if (next !== undefined) {
        this.move(next, WALK);
        return true;
      }
      if (job.kind !== 'walk') {
        this.action = { job, seconds: job.kind === 'dig' ? TILES[world.get(job.x, job.y)].seconds / this.pick.speed : PLACE, elapsed: 0 };
        return true;
      }
    }
    this.stuck = true;
    return true;
  }

  private move (to: Point, seconds: number): void {
    this.from = { x: this.x, y: this.y };
    this.x = to.x;
    this.y = to.y;
    this.action = { seconds, elapsed: 0 };
  }

  private finish (job: Job): GameEvent {
    const { world } = this;
    const { kind, x, y, item } = job;
    this.remove(job);
    this.stuck = false;
    if (kind === 'dig' || item === undefined) {
      const relics = this.carried.relic;
      this.take(x, y);
      for (let above = y - 1; world.has(x, above) && TILES[world.get(x, above)].falls === true; above--) {
        this.take(x, above);
      }
      return this.carried.relic > relics ? 'found' : 'dug';
    }
    world.set(x, y, ITEMS[item].places ?? AIR);
    this.carried[item]--;
    if (x === this.x && y === this.y && world.solid(x, y)) { // built underfoot
      this.y--;
      this.from = { x: this.x, y: this.y };
    }
    return 'placed';
  }

  /** Leaves air, and carries off what was there */
  private take (x: number, y: number): void {
    const { drops } = TILES[this.world.get(x, y)];
    this.world.set(x, y, AIR);
    if (drops !== undefined) {
      this.carried[drops]++;
    }
    this.jobs = this.jobs.filter((job) => job.kind !== 'dig' || job.x !== x || job.y !== y); // it may have come down with a tree
  }

  /** The closest place to do a job from */
  private nearest (job: Job, paths: Paths): Point | undefined {
    if (job.kind === 'walk') {
      return paths.distance(job.x, job.y) < Infinity ? job : undefined;
    }
    if (job.kind === 'dig' && this.missing(job.x, job.y) !== undefined) {
      return undefined;
    }
    if (job.item !== undefined && (this.carried[job.item] === 0 || !this.held(job.x, job.y))) {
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
    if (!world.stands(x, y)) {
      return false; // falling
    }
    if (x === job.x && y === job.y) {
      // Room to stand on what's built
      return !world.solid(x, y - 1) || job.item === undefined || !TILES[ITEMS[job.item].places ?? AIR].solid;
    }
    return x === job.x || y === job.y || !world.solid(x, job.y) || !world.solid(job.x, y);
  }

  /** Whether something put here would have a tile to hold on to, now or, if asked, once what's ordered is there */
  private held (x: number, y: number, later = false): boolean {
    return [[x, y + 1], [x - 1, y], [x + 1, y], [x, y - 1]].some(([across, down]) =>
      this.world.solid(across, down) || this.world.climbs(across, down) || later && this.jobs.some((job) => job.kind === 'place' && job.x === across && job.y === down));
  }
}
