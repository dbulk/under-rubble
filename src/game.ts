import { bestPick, canMake, make, missing, outdone } from './carrying.ts';
import { CREATURES, Creatures, clear, type Creature } from './creatures.ts';
import { daylight } from './day.ts';
import { HEAL, HEALTH, damage, wakingSpot } from './falls.ts';
import { pack, unpack, type Save } from './format.ts';
import { ITEMS, nothing, type ItemName } from './items.ts';
import { Jobs, type Job } from './jobs.ts';
import { Light } from './light.ts';
import { moves } from './paths.ts';
import { seeded, type Seeded } from './random.ts';
import type { Recipe } from './recipes.ts';
import { AIR, RELIC, TILES } from './tiles.ts';
import { pass } from './time.ts';
import { Walker } from './walker.ts';
import { generate, type Point, type World } from './world.ts';

const PLACE = 0.15; // seconds
const REACH = 40; // how close the relic can be sensed from, in tiles, which is well short of the surface
const STRIKE = 2.3; // how close a creature has to be to drive it off, in tiles

/**
 * Lost is when there's no way to where it was to walk, found is digging up the relic, and won is bringing it to the surface.
 * Hurt is losing health to a fall, and bitten to a creature. Woke is coming to at the surface after losing the last of it.
 * Stirs is a creature setting off for the digger, and drove is driving one off.
 */
export type GameEvent = 'dug' | 'placed' | 'lost' | 'found' | 'won' | 'hurt' | 'bitten' | 'woke' | 'stirs' | 'drove';

interface Task {
  readonly job: Job
  /** The tile being dug or built, which may be on the way to the job */
  readonly at: Point
  readonly seconds: number
  elapsed: number
}

/** The rules: someone who walks, digs and builds, a job at a time. Time is in seconds, and only passes in step(). */
export class Game {
  readonly world: World;
  readonly carried = nothing();
  readonly creatures: Creatures;
  /** What taps build with, or undefined for bare hands, which only dig and walk */
  holding: ItemName | undefined;
  /** Whether the relic has been brought up. The game goes on after. */
  won = false;
  health = HEALTH;
  /** The row the relic has to be taken back down to before bringing it up counts, or 0. Waking with it isn't bringing it up. */
  relicRow = 0;
  /** Seconds of play so far */
  clock = 0;
  private readonly digger: Walker;
  private readonly orders: Jobs;
  private readonly random: Seeded;
  private readonly lit = new Light();
  private task: Task | undefined; // never while the digger is moving
  private strike: { readonly creature: Creature, readonly seconds: number, elapsed: number } | undefined; // which any task waits for
  private relic: number | undefined; // where it is in the tiles, or -1 for nowhere, once looked for

  constructor (world: World, start: Point, random = seeded(0)) {
    this.world = world;
    this.random = random;
    this.digger = new Walker(world, start);
    this.orders = new Jobs(world, this.carried);
    this.creatures = new Creatures(world, seeded(~random.state), () => this.light);
  }

  static create (seed: number): Game {
    const random = seeded(seed);
    const world = generate(random);
    return new Game(world, world.landing(Math.floor(world.width / 2), 0), random);
  }

  /** The game in a save, or undefined if it can't be read */
  static restore (data: unknown): Game | undefined {
    const unpacked = unpack(data);
    if (unpacked === undefined) {
      return undefined;
    }
    const { save, world, random } = unpacked;
    const game = new Game(world, save, random);
    game.clock = save.clock ?? 0;
    Object.assign(game.carried, save.carried);
    game.holding = save.holding;
    game.won = save.won === true;
    game.health = save.health ?? HEALTH;
    game.digger.fallen = save.fallen ?? 0;
    game.relicRow = save.relicRow ?? 0;
    if (save.creatures !== undefined) {
      game.creatures.load(save.creatures);
    }
    game.jobs = save.jobs.map((order) => ({ ...order, blocked: false }));
    return game;
  }

  save (): Save {
    return pack(this, this.random);
  }

  /** The tile the digger is in, or is moving into */
  get x (): number {
    return this.digger.x;
  }

  set x (x: number) {
    this.digger.x = x;
  }

  get y (): number {
    return this.digger.y;
  }

  set y (y: number) {
    this.digger.y = y;
  }

  /** The tile the digger is moving out of, or the same one when still */
  get from (): Point {
    return this.digger.from;
  }

  /** Where to draw the digger, between tiles while moving */
  get position (): Point {
    return this.digger.position;
  }

  /** Tiles fallen so far, while falling */
  get fallen (): number {
    return this.digger.fallen;
  }

  get jobs (): Job[] {
    return this.orders.list;
  }

  set jobs (jobs: Job[]) {
    this.orders.list = jobs;
  }

  /** How bright the sky is now, as a level of light */
  get daylight (): number {
    return daylight(this.clock);
  }

  /** How bright each tile is now. What the digger can see by isn't in it, so creatures don't mind that. */
  get light (): Light {
    this.lit.update(this.world, this.daylight);
    return this.lit;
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
    const { task } = this;
    return task && { job: task.job, at: task.at, done: task.elapsed / task.seconds };
  }

  /** The creature being driven off, and how much of that is done, from 0 to 1 */
  get driving (): { creature: Creature, done: number } | undefined {
    const { strike } = this;
    return strike && { creature: strike.creature, done: strike.elapsed / strike.seconds };
  }

  /** What the best pickaxe carried can do */
  get pick (): { readonly power: number, readonly speed: number } {
    return bestPick(this.carried);
  }

  /** The pickaxe it would take to dig here, or undefined if what's carried will do */
  missing (x: number, y: number): ItemName | undefined {
    return missing(this.carried, this.world, x, y);
  }

  /** Whether it's a pickaxe no better than the one carried */
  outdone (item: ItemName): boolean {
    return outdone(this.carried, item);
  }

  canMake (recipe: Recipe): boolean {
    return canMake(this.carried, recipe);
  }

  make (recipe: Recipe): void {
    if (this.canMake(recipe)) {
      make(this.carried, recipe);
      this.orders.retry(); // it may be what a job was waiting for
    }
  }

  /**
   * Digs what's there, or fills a gap with what's held, or walks there. A tile with a job, or on the route to one, loses it instead.
   * Ladders and torches are dug like anything else. A creature there, if it's close, is driven off instead.
   */
  tap (x: number, y: number): void {
    if (!this.world.has(x, y) || this.drive(({ walker }) => [walker, walker.from].some((at) => at.x === x && at.y === y))) {
      return;
    }
    const { holding } = this;
    const job = this.orders.find(x, y);
    if (job !== undefined) {
      this.orders.remove(job);
      if (this.task?.job === job) {
        this.task = undefined;
      }
    } else if (this.world.get(x, y) !== AIR) {
      this.orders.add('dig', x, y);
    } else if (holding !== undefined && this.orders.spare(holding) > 0 && this.orders.held(x, y, true)) {
      this.orders.add('place', x, y, holding);
    } else {
      const { x: across, y: down } = this.world.landing(x, y);
      this.orders.add('walk', across, down);
    }
  }

  /**
   * The same orders for the tile beside the digger, for keys: walks, climbs, and digs what's in the way if it can.
   * Up with nothing overhead cuts the tree there, or builds underfoot with what's held. With dig, ladders and torches are dug too. Ignored while there are jobs to do.
   * A creature that way, or on top of the digger, is driven off instead, even then.
   */
  nudge (dx: number, dy: number, dig = false): void {
    if (this.drive(({ walker }) => {
      const [across, down] = [walker.x - this.x, walker.y - this.y];
      return across === 0 && down === 0 || (dx === 0 ? across === 0 && down * dy > 0 : across * dx > 0);
    }) || this.orders.busy) {
      return;
    }
    const { world, x, y, holding } = this;
    const [across, down] = [x + dx, y + dy];
    const digs = dig && world.has(across, down) && world.get(across, down) !== AIR;
    const step = digs ? undefined : moves(world, x, y).find((to) => to.x === across && (dx !== 0 || to.y === down));
    if (step !== undefined) {
      this.orders.add('walk', step.x, step.y);
    } else if (digs || world.solid(across, down)) {
      if (world.has(across, down) && this.missing(across, down) === undefined) {
        this.orders.add('dig', across, down);
      }
    } else if (dy < 0 && TILES[world.get(x, y)].falls === true) {
      this.orders.add('dig', x, y);
    } else if (dy < 0 && world.get(x, y) === AIR) {
      if (holding !== undefined && this.carried[holding] > 0) {
        this.orders.add('place', x, y, holding);
      }
    }
  }

  step (dt: number): GameEvent[] {
    const from = this.clock;
    const events = this.act(dt);
    const { stirs, harm } = this.creatures.step(from, this.clock, this.digger, this.strike?.creature);
    if (stirs) {
      events.push('stirs');
    }
    return harm > 0 ? [...events, 'bitten', ...this.lose(harm)] : events;
  }

  /** Everything but the creatures */
  private act (dt: number): GameEvent[] {
    const { digger, orders } = this;
    const now = this.clock;
    this.clock += dt;
    // By the clock, so it's the same however long the steps are
    this.health = Math.min(HEALTH, this.health + Math.floor(this.clock / HEAL) - Math.floor(now / HEAL));
    pass(this.world, this.random, now, this.clock, () =>
      [digger, digger.from, ...orders.list.flatMap((job) => [job, ...job.route ?? []])].map(({ x }) => x));
    if (this.strike !== undefined && !digger.moving && digger.fallen === 0 && this.world.stands(this.x, this.y)) {
      return this.hit(this.strike, dt);
    }
    if (!digger.moving && this.task === undefined) {
      const happened = this.begin();
      if (happened.length > 0) {
        return happened;
      }
    }
    const events: GameEvent[] = [];
    const { task } = this;
    if (task !== undefined) {
      task.elapsed += dt;
      if (task.elapsed < task.seconds) {
        return [];
      }
      this.task = undefined;
      events.push(this.finish(task));
    } else if (!digger.advance(dt)) {
      return [];
    }
    if (this.y >= this.relicRow) {
      this.relicRow = 0;
    }
    if (!this.won && this.relicRow === 0 && this.carried.relic > 0 && !this.world.underground(this.x, this.y)) {
      this.won = true;
      events.push('won');
    }
    return events;
  }

  /** Takes health away for a fall, and wakes the digger at the surface if that was the last of it */
  hurt (harm: number): GameEvent[] {
    this.orders.retry(); // there may be a safer way from where they've ended up
    return ['hurt', ...this.lose(harm)];
  }

  private lose (harm: number): GameEvent[] {
    this.health = Math.max(0, this.health - harm);
    if (this.health > 0) {
      return [];
    }
    this.wake();
    return ['woke'];
  }

  /** Starts to drive off a creature like this, if one is close. Returns whether there was one. */
  private drive (wanted: (creature: Creature) => boolean): boolean {
    const creature = this.creatures.list.find((other) => other.scared === 0 && this.near(other, STRIKE) && wanted(other));
    if (creature !== undefined && this.strike?.creature !== creature) {
      this.strike = { creature, seconds: CREATURES[creature.kind].seconds / this.pick.speed, elapsed: 0 };
    }
    return creature !== undefined;
  }

  private near ({ walker }: Creature, tiles: number): boolean {
    return Math.hypot(walker.x - this.x, walker.y - this.y) <= tiles && clear(this.world, this.digger, walker);
  }

  /** Carries on driving one off, unless it has got away by itself */
  private hit (strike: NonNullable<Game['strike']>, dt: number): GameEvent[] {
    const { creature, seconds } = strike;
    strike.elapsed += dt;
    const there = this.creatures.list.includes(creature) && this.near(creature, 2 * STRIKE);
    if (there && strike.elapsed < seconds) {
      return [];
    }
    this.strike = undefined;
    if (!there) {
      return [];
    }
    this.creatures.scare(creature);
    return ['drove'];
  }

  /** Everything carried is kept. Jobs aren't, or it could walk back and fall the same way for ever. */
  private wake (): void {
    const { digger } = this;
    if (!this.won && this.carried.relic > 0) {
      this.relicRow = Math.max(this.relicRow, this.y);
    }
    digger.put(wakingSpot(this.world) ?? digger);
    digger.fallen = 0;
    this.task = undefined;
    this.strike = undefined;
    this.creatures.list = []; // none are close when they come to
    this.jobs = [];
    this.orders.retry();
    this.health = HEALTH;
  }

  /** Falls, or lands, or takes a step towards the next job, or starts on it. Returns what happened, if anything did. */
  private begin (): GameEvent[] {
    const { digger } = this;
    if (digger.fall()) {
      return [];
    }
    const harm = damage(digger.land());
    if (harm > 0) {
      return this.hurt(harm);
    }
    const next = this.orders.next(digger);
    if (next === undefined || next === 'lost') {
      return next === undefined ? [] : ['lost'];
    }
    const { job, step, at } = next;
    if (step !== undefined) {
      digger.walk(step);
    } else if (job.kind !== 'walk') {
      const seconds = job.kind === 'dig' ? TILES[this.world.get(at.x, at.y)].seconds / this.pick.speed : PLACE;
      this.task = { job, at, seconds, elapsed: 0 };
    }
    return [];
  }

  private finish ({ job, at: { x, y } }: Task): GameEvent {
    const { world, digger, orders } = this;
    const { kind, item } = job;
    if (x === job.x && y === job.y) {
      orders.remove(job);
    }
    if (kind === 'dig' || item === undefined) {
      const relics = this.carried.relic;
      orders.follow(() => { this.dig(x, y); });
      return this.carried.relic > relics ? 'found' : 'dug';
    }
    world.build(x, y, ITEMS[item].places ?? AIR);
    this.carried[item]--;
    if (x === digger.x && y === digger.y && world.solid(x, y)) { // built underfoot
      digger.put({ x, y: y - 1 });
    }
    return 'placed';
  }

  /** Takes a tile, and any tree that stood on it */
  private dig (x: number, y: number): void {
    const { world } = this;
    this.take(x, y);
    for (let above = y - 1; world.has(x, above) && TILES[world.get(x, above)].falls === true; above--) {
      this.take(x, above);
    }
  }

  /** Leaves air, and carries off what was there */
  private take (x: number, y: number): void {
    const { drops } = TILES[this.world.get(x, y)];
    this.world.set(x, y, AIR);
    if (drops !== undefined) {
      this.carried[drops]++;
    }
    this.orders.dug(x, y);
  }
}
