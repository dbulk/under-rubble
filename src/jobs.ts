import { bestPick, missing } from './carrying.ts';
import { Dug, HARM, drop } from './falls.ts';
import { ITEMS, type Carried, type ItemName } from './items.ts';
import { Paths } from './paths.ts';
import { AIR, RELIC, TILES } from './tiles.ts';
import { tunnels, type Dig } from './tunnel.ts';
import type { Point, World } from './world.ts';

export type Kind = 'dig' | 'place' | 'walk';

export interface Order extends Point {
  readonly kind: Kind
  /** What to build with, when placing */
  readonly item?: ItemName
}

export interface Job extends Order {
  /** Whether there was no way to walk to it when last tried. Without a route either, it waits for the world to change. */
  blocked: boolean
  /** For a dig that can't be walked to, or only with a fall that hurts: what's left to dig on the way, in order, and then the job itself */
  route?: readonly Dig[]
}

/** What to do next for a job: a step on the way, or if there's none, a tile to work on, which may be on the way too */
export interface Next {
  readonly job: Job
  readonly step?: Point
  readonly at: Point
}

/** What has been ordered, and which of it to do next */
export class Jobs {
  list: Job[] = [];
  private readonly world: World;
  private readonly carried: Carried;
  private stuck = false; // no job can be done until something changes
  private planned = -1; // the world's changes when routes were last worked out, or -1 to do it again
  private readonly weighed = new Set<Job>(); // digs with a fall that hurts, that digging has been looked into for
  private seen = -1; // the world's changes that holds for, as planned does

  constructor (world: World, carried: Carried) {
    this.world = world;
    this.carried = carried;
  }

  /** Whether any of them can be got on with */
  get busy (): boolean {
    return this.list.some(({ blocked, route }) => !blocked || route !== undefined);
  }

  /** The job at a tile, or with it on its route */
  find (x: number, y: number): Job | undefined {
    return this.list.find((job) => job.x === x && job.y === y) ??
      this.list.find(({ route }) => route?.some((dig) => dig.x === x && dig.y === y));
  }

  add (kind: Kind, x: number, y: number, item?: ItemName): void {
    const others = this.list.filter((job) => job.x !== x || job.y !== y);
    this.list = [...others, { kind, x, y, item, blocked: false }];
    this.retry();
  }

  remove (job: Job): void {
    this.list = this.list.filter((other) => other !== job);
    this.planned = -1; // it may have led somewhere else
  }

  /** For when something has changed that a job may have been waiting for */
  retry (): void {
    this.stuck = false;
    this.planned = -1;
    this.seen = -1;
  }

  /** Does some digging on the way to a job, which the other routes still hold after, if they did before */
  follow (dig: () => void): void {
    const held = this.planned === this.world.changes;
    const seen = this.seen === this.world.changes;
    dig();
    if (held) {
      this.planned = this.world.changes;
    }
    if (seen) {
      this.seen = this.world.changes;
    }
  }

  /** For when a tile has been dug, whichever job that was for, as it may have come down with a tree */
  dug (x: number, y: number): void {
    this.list = this.list.filter((job) => job.kind !== 'dig' || job.x !== x || job.y !== y);
    for (const job of this.list) {
      job.route = job.route?.filter((dig) => dig.x !== x || dig.y !== y);
    }
  }

  /** How much of something will be carried once every job is done */
  spare (item: ItemName): number {
    return this.list.reduce((sum, { kind, x, y, item: used }) =>
      sum + (kind === 'dig' && TILES[this.world.get(x, y)].drops === item ? 1 : kind === 'place' && used === item ? -1 : 0), this.carried[item]);
  }

  /** Whether something put here would have a tile to hold on to, now or, if asked, once what's ordered is there */
  held (x: number, y: number, later = false): boolean {
    return [[x, y + 1], [x - 1, y], [x + 1, y], [x, y - 1]].some(([across, down]) =>
      this.world.solid(across, down) || this.world.climbs(across, down) || later && this.list.some((job) => job.kind === 'place' && job.x === across && job.y === down));
  }

  /**
   * What to do from here for the first job that can be done, or undefined if there's none. A walk with no way there is given up on, and lost.
   * Jobs that take digging to get to wait for those that don't. Digging to be spared a fall is done in turn.
   */
  next (from: Point): Next | 'lost' | undefined {
    if (this.list.length === 0 || this.stuck) {
      return undefined;
    }
    const paths = new Paths(this.world, from);
    this.forget();
    let ready: Job | undefined;
    let place: Point | undefined;
    for (const job of this.list) {
      if (job.route !== undefined) {
        if (job.blocked) {
          continue; // it keeps digging, even if that opens a long way around
        }
        place = job.route[0].from; // digging to be spared a fall
        if (paths.distance(place.x, place.y) < Infinity) {
          ready = job;
          break;
        }
        job.route = undefined;
        this.weighed.delete(job);
        this.planned = -1;
      }
      const found = this.nearest(job, paths);
      place = found?.place;
      job.blocked = found === undefined;
      if (found !== undefined) {
        if (job.kind === 'dig' && found.cost >= HARM) {
          place = this.weigh(job, from, found.cost)?.[0].from ?? place;
        }
        ready = job;
        break;
      }
      if (job.kind === 'walk') {
        this.remove(job);
        return 'lost';
      }
    }
    this.plan(from);
    const job = ready ?? this.list.find(({ route }) => route !== undefined);
    const dig = job?.route?.[0];
    place ??= dig?.from;
    if (job === undefined || place === undefined || paths.distance(place.x, place.y) === Infinity) {
      this.stuck = true;
      return undefined;
    }
    const step = paths.first(place.x, place.y);
    if (job.kind === 'walk' && (step === undefined || step.x === place.x && step.y === place.y)) {
      this.remove(job); // as good as there, so the next key counts
    }
    return { job, step, at: dig ?? job };
  }

  /** Works out how to dig to what can't be walked to, if anything has changed since it last did */
  private plan (from: Point): void {
    const { world, carried } = this;
    if (this.planned === world.changes) {
      return;
    }
    this.planned = world.changes;
    const jobs = this.list.filter((job) => job.kind === 'dig' && job.blocked && missing(carried, world, job.x, job.y) === undefined);
    if (jobs.length > 0) {
      const ways = tunnels(world, from, jobs, this.wayTimes());
      jobs.forEach((job, i) => { job.route = ways[i]?.route; });
    }
  }

  /** Once something has changed, drops what was dug to be spared a fall, to be looked into again */
  private forget (): void {
    if (this.seen !== this.world.changes) {
      this.seen = this.world.changes;
      this.weighed.clear();
      for (const job of this.list) {
        if (!job.blocked) {
          job.route = undefined;
        }
      }
    }
  }

  /** For a dig that can be walked to at this cost, with a fall in it: digs instead if that falls less far. Returns the way. It only looks once until something changes. */
  private weigh (job: Job, from: Point, cost: number): readonly Dig[] | undefined {
    if (!this.weighed.has(job)) {
      this.weighed.add(job);
      const [way] = tunnels(this.world, from, [job], this.wayTimes());
      if (way !== undefined && way.harm < Math.floor(cost / HARM)) {
        job.route = way.route;
      }
    }
    return job.route;
  }

  /** How long each tile takes to dig on the way to somewhere else. What was built, and the relic, are only dug when asked for. */
  private wayTimes (): (x: number, y: number) => number {
    const { world } = this;
    const { power, speed } = bestPick(this.carried);
    const times = TILES.map(({ hardness, seconds }, tile) => hardness > power || tile === RELIC ? Infinity : seconds / speed);
    return (x, y) => world.has(x, y) && world.built[y * world.width + x] === 0 ? times[world.get(x, y)] : Infinity;
  }

  /** The closest place to do a job from, where neither getting there nor digging from there means a fall that hurts, if there's one */
  private nearest (job: Job, paths: Paths): { place: Point, cost: number } | undefined {
    if (job.kind === 'walk') {
      const cost = paths.distance(job.x, job.y);
      return cost < Infinity ? { place: job, cost } : undefined;
    }
    if (job.kind === 'dig' && missing(this.carried, this.world, job.x, job.y) !== undefined) {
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
          const cost = distance + (job.kind === 'dig' ? HARM * this.undercut(x, y, job) : 0);
          if (cost < least) {
            nearest = { x, y };
            least = cost;
          }
        }
      }
    }
    return nearest && { place: nearest, cost: least };
  }

  /** What it takes from health to dig a tile from here, if that's what was holding them up */
  private undercut (x: number, y: number, dig: Point): number {
    const after = new Dug(this.world, [dig.y * this.world.width + dig.x]);
    return drop(after, x, y);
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
}
