import { daylight } from './day.ts';
import { ITEMS, ITEM_NAMES, nothing, type Carried, type ItemName } from './items.ts';
import { FALL, Paths, WADE, WALK, moves } from './paths.ts';
import { seeded, type Seeded } from './random.ts';
import type { Recipe } from './recipes.ts';
import { AIR, RELIC, TILES } from './tiles.ts';
import { sprout } from './trees.ts';
import { tunnels, type Dig } from './tunnel.ts';
import { FLOWS, Water } from './water.ts';
import { World, bury, generate, type Point } from './world.ts';

const PLACE = 0.15; // seconds
const HANDS = { power: 0, speed: 1 };
const VERSION = 3; // of the save
const REACH = 40; // how close the relic can be sensed from, in tiles, which is well short of the surface
const SPROUT = 20; // seconds between tries at growing a tree

/** Lost is when there's no way to where it was to walk, found is digging up the relic, and won is bringing it to the surface */
export type GameEvent = 'dug' | 'placed' | 'lost' | 'found' | 'won';
type Kind = 'dig' | 'place' | 'walk';

interface Order extends Point {
  readonly kind: Kind
  /** What to build with, when placing */
  readonly item?: ItemName
}

export interface Job extends Order {
  /** Whether there was no way to walk to it when last tried. Without a route either, it waits for the world to change. */
  blocked: boolean
  /** For a dig that can't be walked to: what's left to dig on the way, in order, and then the job itself */
  route?: readonly Dig[]
}

interface Action {
  /** The job being worked on, or undefined for a move */
  readonly job?: Job
  /** The tile being worked on, which may be on the way to the job */
  readonly at?: Point
  readonly seconds: number
  elapsed: number
}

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
  /** Seconds of play. This and the next aren't in older saves. */
  readonly clock?: number
  /** Where the random numbers have got to */
  readonly random?: number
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
  /** Seconds of play so far */
  clock = 0;
  jobs: Job[] = [];
  private from: Point; // the tile being moved out of
  private action: Action | undefined;
  private stuck = false; // no job can be done until something changes
  private relic: number | undefined; // where it is in the tiles, or -1 for nowhere, once looked for
  private planned = -1; // the world's changes when routes were last worked out, or -1 to do it again

  private readonly random: Seeded;

  constructor (world: World, start: Point, random = seeded(0)) {
    this.world = world;
    this.random = random;
    this.x = start.x;
    this.y = start.y;
    this.from = start;
  }

  static create (seed: number): Game {
    const random = seeded(seed);
    const world = generate(random);
    return new Game(world, world.landing(Math.floor(world.width / 2), 0), random);
  }

  /** The game in a save, or undefined if it can't be read */
  static restore (data: unknown): Game | undefined {
    const save = data as Save | null | undefined;
    if (save?.version !== VERSION || !(save.tiles instanceof Uint8Array) || save.tiles.length !== save.width * save.height ||
      save.tiles.some((tile) => tile >= TILES.length) || !(save.ground instanceof Uint8Array) || save.ground.length !== save.width ||
      save.built !== undefined && (!(save.built instanceof Uint8Array) || save.built.length !== save.tiles.length) ||
      save.clock !== undefined && !(Number.isFinite(save.clock) && save.clock >= 0) ||
      save.random !== undefined && save.random !== (save.random | 0)) {
      return undefined;
    }
    const world = new World(save.width, save.height, save.tiles.slice(), save.ground.slice(), save.built?.slice());
    if (save.built === undefined) {
      world.guessBuilt();
    }
    if (world.solid(save.x, save.y) || save.water !== undefined && !Water.fits(world, save.water)) {
      return undefined;
    }
    if (save.water !== undefined) {
      world.water.load(save.water);
    }
    // An older save gets a state made from its tiles, so it's the same each time it's loaded
    const state = save.random ?? save.tiles.reduce((hash, tile) => Math.imul(hash ^ tile, 16777619), save.x);
    const game = new Game(world, { x: save.x, y: save.y }, seeded(state));
    game.clock = save.clock ?? 0;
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
    const { world: { width, height, tiles, ground, built, water }, x, y, carried, holding, won, clock, random } = this;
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
      clock,
      random: random.state | 0,
      jobs: this.jobs.map(({ kind, item, x, y }) => ({ kind, item, x, y }))
    };
  }

  /** Where to draw the digger, between tiles while moving */
  get position (): Point {
    const { action, from, x, y } = this;
    const part = action === undefined || action.job !== undefined ? 1 : action.elapsed / action.seconds;
    return { x: from.x + (x - from.x) * part, y: from.y + (y - from.y) * part };
  }

  /** How bright the sky is now, as a level of light */
  get daylight (): number {
    return daylight(this.clock);
  }

  /** How strong the sign of the relic is where the digger is: 0 for none, rising to 1 beside it */
  get hint (): number {
    if (this.won || this.carried.relic > 0) {
      return 0;
    }
    const { width, tiles } = this.world;
    const place = this.relic ??= tiles.indexOf(RELIC);
    if (tiles[place] !== RELIC) {
      return 0;
    }
    const distance = Math.hypot(place % width - this.x, Math.floor(place / width) - this.y);
    return Math.max(0, Math.min(1, (REACH - distance) / (REACH - 1)));
  }

  /** The job being worked on, the tile being dug or built for it, and how much of that is done, from 0 to 1 */
  get work (): { job: Job, at: Point, done: number } | undefined {
    const { action } = this;
    return action?.job && { job: action.job, at: action.at ?? action.job, done: action.elapsed / action.seconds };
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
      this.planned = -1;
    }
  }

  /**
   * Digs what's there, or fills a gap with what's held, or walks there. A tile with a job, or on the route to one, loses it instead.
   * Ladders and torches are dug like anything else.
   */
  tap (x: number, y: number): void {
    if (!this.world.has(x, y)) {
      return;
    }
    const { holding } = this;
    const job = this.jobs.find((job) => job.x === x && job.y === y) ??
      this.jobs.find(({ route }) => route?.some((dig) => dig.x === x && dig.y === y));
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
    if (this.jobs.some(({ blocked, route }) => !blocked || route !== undefined)) {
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
    this.pass(dt);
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
    const events = action.job === undefined ? [] : [this.finish(action.job, action.at ?? action.job)];
    if (!this.won && this.carried.relic > 0 && !this.world.underground(this.x, this.y)) {
      this.won = true;
      events.push('won');
    }
    return events;
  }

  /** Moves the clock on, and the water, and tries for a tree each time one is due */
  private pass (dt: number): void {
    let tick = Math.floor(this.clock * FLOWS);
    this.clock += dt;
    const last = Math.floor(this.clock * FLOWS);
    while (tick < last) {
      tick++;
      this.world.water.flow(tick);
      if (tick % (SPROUT * FLOWS) !== 0) {
        continue;
      }
      const used = [this, this.from, ...this.jobs.flatMap((job) => [job, ...job.route ?? []])];
      sprout(this.world, this.random, used.map(({ x }) => x));
    }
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
    this.planned = -1;
  }

  private remove (job: Job): void {
    this.jobs = this.jobs.filter((other) => other !== job);
    this.planned = -1; // it may have led somewhere else
    if (this.action?.job === job) {
      this.action = undefined;
    }
  }

  /**
   * Falls, or starts on the first job that can be done, or takes a step towards it. Returns false if it gave up on a walk.
   * Jobs that take digging to get to wait for those that don't.
   */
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
    let ready: Job | undefined;
    let place: Point | undefined;
    for (const job of this.jobs) {
      if (job.route !== undefined) {
        continue; // it keeps digging, even if that opens a long way around
      }
      place = this.nearest(job, paths);
      job.blocked = place === undefined;
      if (place !== undefined) {
        ready = job;
        break;
      }
      if (job.kind === 'walk') {
        this.remove(job);
        return false;
      }
    }
    this.plan();
    const job = ready ?? this.jobs.find(({ route }) => route !== undefined);
    const dig = job?.route?.[0];
    place ??= dig?.from;
    if (job === undefined || place === undefined || paths.distance(place.x, place.y) === Infinity) {
      this.stuck = true;
      return true;
    }
    const next = paths.first(place.x, place.y);
    if (job.kind === 'walk' && (next === undefined || next.x === place.x && next.y === place.y)) {
      this.remove(job); // as good as there, so the next key counts
    }
    if (next !== undefined) {
      this.move(next, this.world.water.deep(next.x, next.y) ? WALK * WADE : WALK);
    } else if (job.kind !== 'walk') {
      const at = dig ?? job;
      this.action = { job, at, seconds: job.kind === 'dig' ? this.digTime(at.x, at.y) : PLACE, elapsed: 0 };
    }
    return true;
  }

  /** Works out how to dig to what can't be walked to, if anything has changed since it last did */
  private plan (): void {
    const { world, x, y } = this;
    if (this.planned === world.changes) {
      return;
    }
    this.planned = world.changes;
    const jobs = this.jobs.filter((job) => job.kind === 'dig' && job.blocked && this.missing(job.x, job.y) === undefined);
    if (jobs.length > 0) {
      const routes = tunnels(world, { x, y }, jobs, this.wayTimes());
      jobs.forEach((job, i) => { job.route = routes[i]; });
    }
  }

  /** How long each tile takes to dig on the way to somewhere else. What was built, and the relic, are only dug when asked for. */
  private wayTimes (): (x: number, y: number) => number {
    const { world, pick: { power, speed } } = this;
    const times = TILES.map(({ hardness, seconds }, tile) => hardness > power || tile === RELIC ? Infinity : seconds / speed);
    return (x, y) => world.has(x, y) && world.built[y * world.width + x] === 0 ? times[world.get(x, y)] : Infinity;
  }

  private digTime (x: number, y: number): number {
    return TILES[this.world.get(x, y)].seconds / this.pick.speed;
  }

  private move (to: Point, seconds: number): void {
    this.from = { x: this.x, y: this.y };
    this.x = to.x;
    this.y = to.y;
    this.action = { seconds, elapsed: 0 };
  }

  private finish (job: Job, { x, y }: Point): GameEvent {
    const { world } = this;
    const { kind, item } = job;
    const onTheWay = x !== job.x || y !== job.y;
    const followed = onTheWay && this.planned === world.changes;
    if (!onTheWay) {
      this.remove(job);
    }
    this.stuck = false;
    if (kind === 'dig' || item === undefined) {
      const relics = this.carried.relic;
      this.take(x, y);
      for (let above = y - 1; world.has(x, above) && TILES[world.get(x, above)].falls === true; above--) {
        this.take(x, above);
      }
      if (followed) {
        this.planned = world.changes; // as the route expected
      }
      return this.carried.relic > relics ? 'found' : 'dug';
    }
    world.build(x, y, ITEMS[item].places ?? AIR);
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
    for (const job of this.jobs) {
      job.route = job.route?.filter((dig) => dig.x !== x || dig.y !== y);
    }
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
