// A bot that plays from bare hands to the relic and back up, through the orders a player has: tap, nudge, make, holding and step.
// node test/bot.ts [how many seeds] [the first] [--seen]
// It knows more than a player could: it reads the whole world, so it sees ore in the dark, where the relic is and where there's a way.
// With --seen it only goes for what has been lit or close by, and digs about to find the rest, following hint to the relic.
// Even then it knows roughly how deep each thing lies, the exact value of hint, and every way that's open on the way up.
import { isDeepStrictEqual } from 'node:util';
import { availableParallelism } from 'node:os';
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';
import { clear } from '../src/creatures.ts';
import { HARM, HEALTH } from '../src/falls.ts';
import { Game, type GameEvent } from '../src/game.ts';
import { ITEM_NAMES, type ItemName } from '../src/items.ts';
import { STEP } from '../src/loop.ts';
import { Paths } from '../src/paths.ts';
import { RECIPES } from '../src/recipes.ts';
import { AIR, COPPER, EARTH, GRANITE, IRON, RELIC, STONE, TRUNK } from '../src/tiles.ts';
import type { Point } from '../src/world.ts';

const LIMIT = 2 * 60 * 60; // seconds of play before giving up on a seed
const LOOK = 24; // steps from one look around to the next, which is a tenth of a second
const STALL = 60; // seconds with nothing changing before an order is given up on
const LONGEST = 900; // and the most for any one order
const SAVES = 30; // seconds between checks that a save restores the same
const CLOSE = 2.3; // tiles a lurker can be driven off from, as STRIKE in game.ts
const SIGHT = 5; // tiles around the digger that can be made out in the dark, a little short of GLOW in renderer.ts
const DEPTHS = { copper: 50, iron: 70, relic: 91 }; // the rows to look about in, with only what has been seen
const BLOCKS: readonly ItemName[] = ['earth', 'stone', 'granite'];

export const STAGES = ['woodPick', 'copperPick', 'ironPick', 'relic', 'won'] as const;
export const COUNTS = ['hurt', 'woke', 'bitten', 'drove', 'unfinished'] as const;
/** How it got back up: tiles climbed, what was built and dug to do it, and wood cut for it */
export const CLIMB = ['rows', 'blocks', 'ladders', 'dug', 'wood'] as const;

export interface Result {
  readonly seed: number
  /** Seconds of play when each was got */
  readonly at: Partial<Record<typeof STAGES[number], number>>
  readonly counts: Record<typeof COUNTS[number], number>
  readonly climb: Record<typeof CLIMB[number], number>
  /** Why it didn't win, and where it was */
  readonly stuck?: string
  /** Things the game should never do */
  readonly broken: readonly string[]
}

class GaveUp extends Error {}

class Bot {
  readonly game: Game;
  private readonly seen: Uint8Array | undefined; // the tiles it has had a look at, unless it sees everything
  private side = 1; // which way it's looking about
  readonly at: Result['at'] = {};
  readonly counts = { hurt: 0, woke: 0, bitten: 0, drove: 0, unfinished: 0 };
  readonly climb = { rows: 0, blocks: 0, ladders: 0, dug: 0, wood: 0 };
  readonly broken: string[] = [];
  private readonly avoid = new Set<number>(); // tiles that couldn't be got
  private saved = 0; // by the game's clock
  private doing = 'starting';

  constructor (seed: number, onlySeen: boolean) {
    this.game = Game.create(seed);
    if (onlySeen) {
      this.seen = new Uint8Array(this.game.world.tiles.length);
      this.look();
    }
  }

  play (): void {
    this.wood(4);
    this.make('woodPick');
    this.wood(4); // for the two better pickaxes, while up here
    this.mine('copper', [COPPER], () => this.game.carried.copper >= 5, DEPTHS.copper);
    this.make('copperPick');
    this.mine('iron', [IRON], () => this.game.carried.iron >= 5, DEPTHS.iron);
    this.make('ironPick');
    this.fetch();
    this.up();
  }

  get where (): string {
    const { x, y, carried, relicRow } = this.game;
    const has = ITEM_NAMES.filter((item) => carried[item] > 0).map((item) => `${item} ${carried[item]}`).join(', ');
    return `${this.doing} at ${x},${y}${relicRow > 0 ? `, relic row ${relicRow}` : ''}, with ${has || 'nothing'}`;
  }

  private make (item: ItemName): void {
    const recipe = RECIPES.find(({ makes }) => makes === item);
    if (recipe === undefined || !this.game.canMake(recipe)) {
      throw new GaveUp(`can't make ${item}`);
    }
    this.game.make(recipe);
    if (item === 'woodPick' || item === 'copperPick' || item === 'ironPick') {
      this.at[item] = this.game.clock;
    }
  }

  private wood (least: number): void {
    const { world, carried } = this.game;
    while (carried.wood < least) {
      this.doing = 'getting wood';
      // The bottom of a trunk, which brings the rest down
      const tree = this.nearest((tile, x, y) => tile === TRUNK && world.get(x, y + 1) !== TRUNK);
      if (tree === undefined) {
        this.doing = 'waiting for a tree';
        this.wait(20);
        this.avoid.clear();
      } else {
        this.dig(tree);
      }
    }
  }

  private mine (what: string, tiles: readonly number[], enough: () => boolean, depth?: number): void {
    while (!enough()) {
      this.doing = `mining ${what}`;
      const ore = this.nearest((tile) => tiles.includes(tile));
      if (ore !== undefined) {
        this.dig(ore);
      } else if (this.seen === undefined || depth === undefined) {
        throw new GaveUp(`no ${what} left that it can get to`);
      } else {
        this.explore(depth);
      }
    }
  }

  /** Digs somewhere to see what's there: down towards a row, and then along it */
  private explore (row: number): boolean {
    const { game, side } = this;
    const { world, x, y } = game;
    const down = Math.max(-8, Math.min(8, row - y));
    const ways = [[6 * side, down], [-6 * side, down], [12 * side, 0], [-12 * side, 0], [3 * side, 4], [-3 * side, 4]];
    for (const [across, deeper] of ways) {
      const [column, line] = [x + across, y + deeper];
      if (world.has(column, line) && world.solid(column, line) && !this.avoid.has(line * world.width + column) &&
        world.built[line * world.width + column] === 0 && game.missing(column, line) === undefined && this.dig({ x: column, y: line })) {
        this.side = Math.sign(across);
        return true;
      }
    }
    // Or anywhere not seen yet
    const unseen = this.nearest((tile, column, line) => tile !== AIR && this.seen?.[line * world.width + column] === 0, true);
    if (unseen === undefined) {
      throw new GaveUp('nowhere left to look');
    }
    return this.dig(unseen);
  }

  private look (): void {
    const { seen, game } = this;
    if (seen === undefined) {
      return;
    }
    const { light, x, y, world: { width } } = game;
    for (let place = 0; place < seen.length; place++) {
      const [column, row] = [place % width, Math.floor(place / width)];
      if (light.get(column, row) > 0 || Math.hypot(column - x, row - y) <= SIGHT) {
        seen[place] = 1;
      }
    }
  }

  /** Digs up the relic, getting closer first if there's no way to it from here */
  private fetch (): void {
    const { game } = this;
    const { world, carried } = game;
    const place = world.tiles.indexOf(RELIC);
    const relic = { x: place % world.width, y: Math.floor(place / world.width) };
    // Along the bottom, turning back when the sign gets weaker, until it shows
    while (this.seen !== undefined && this.seen[place] === 0) {
      this.doing = 'looking for the relic';
      const before = game.hint;
      this.explore(DEPTHS.relic);
      if (game.hint < before) {
        this.side = -this.side;
      }
    }
    for (let tries = 0; carried.relic === 0; tries++) {
      this.doing = 'digging to the relic';
      if (this.dig(relic)) {
        continue;
      }
      if (tries >= 20) {
        throw new GaveUp('no way to the relic');
      }
      // Somewhere off to one side and above, a different one each time
      const side = (tries % 2 === 0 ? 1 : -1) * (4 + 3 * Math.floor(tries / 2));
      const near = this.nearest((tile, x, y) => tile !== AIR && tile !== RELIC && x === relic.x + side && y === relic.y - 3 - tries % 5);
      if (near !== undefined) {
        this.dig(near);
      }
      this.avoid.delete(place);
    }
    this.at.relic = this.game.clock;
  }

  /** Walks where there's a way up, and otherwise builds underfoot and digs overhead */
  private up (): void {
    const { game } = this;
    const { world } = game;
    let row = game.y;
    let tries = 0;
    while (!game.won) {
      if (game.relicRow > 0) {
        this.down(game.relicRow);
        row = game.y;
        continue;
      }
      this.doing = 'coming up';
      if (++tries > 2000) {
        throw new GaveUp('going round in circles on the way up');
      }
      const paths = new Paths(world, game);
      const top = this.closest(paths, (x, y) => !world.underground(x, y), (x, y) => paths.distance(x, y));
      const higher = top ?? this.closest(paths, (x, y) => y < game.y, (x, y) => y * HARM / 1000 + paths.distance(x, y));
      if (higher !== undefined) {
        this.walk(higher);
      } else {
        this.rise();
      }
      this.climb.rows += Math.max(0, row - game.y);
      row = game.y;
    }
  }

  private rise (): void {
    const { game } = this;
    const { world, carried, x, y } = game;
    if (game.driving !== undefined) { // which up would be taken by
      this.tick();
      return;
    }
    if (world.solid(x, y - 1)) {
      this.climb.dug += this.press() ? 1 : 0;
      return;
    }
    if (world.climbs(x, y)) {
      this.press();
      return;
    }
    if (world.get(x, y) !== AIR) {
      this.dig({ x, y });
      return;
    }
    let item = BLOCKS.find((block) => carried[block] > 0) ?? (carried.ladder > 0 ? 'ladder' as const : undefined);
    if (item === undefined) {
      if (carried.wood === 0) {
        const before = carried.wood;
        this.mine('something to build with', [EARTH, STONE, GRANITE], () => BLOCKS.some((block) => carried[block] > 0) || carried.wood > before);
        return;
      }
      this.make('ladder');
      this.climb.wood++;
      item = 'ladder';
    }
    game.holding = item;
    if (this.press()) {
      this.climb[item === 'ladder' ? 'ladders' : 'blocks']++;
    }
    game.holding = undefined;
  }

  /** The key for up, and waits for what that ordered. Returns whether it got done. */
  private press (): boolean {
    this.game.nudge(0, -1);
    if (this.game.jobs.length === 0) { // a lurker took the key, or there's nothing it can do
      this.tick();
      return false;
    }
    return this.finish(() => this.game.jobs.length === 0);
  }

  /** Back to where it was knocked out */
  private down (row: number): void {
    const { game } = this;
    const { world } = game;
    this.doing = `taking the relic back down to row ${row}`;
    const paths = new Paths(world, game);
    const deep = this.closest(paths, (_, y) => y >= row, (x, y) => paths.distance(x, y));
    if (deep !== undefined) {
      this.walk(deep);
      return;
    }
    const tile = this.nearest((kind, _, y) => kind !== AIR && y === row);
    if (tile === undefined) {
      throw new GaveUp('no way back down');
    }
    this.dig(tile);
  }

  /** The reachable tile to stand on that scores least, of those wanted */
  private closest (paths: Paths, wanted: (x: number, y: number) => boolean, score: (x: number, y: number) => number): Point | undefined {
    const { world } = this.game;
    let best: Point | undefined;
    let least = Infinity;
    for (let y = 0; y < world.height; y++) {
      for (let x = 0; x < world.width; x++) {
        if (paths.distance(x, y) < HARM && !this.avoid.has(y * world.width + x) && world.stands(x, y) && wanted(x, y) && score(x, y) < least) {
          best = { x, y };
          least = score(x, y);
        }
      }
    }
    return best;
  }

  /** The tile wanted that looks quickest to get to and this pickaxe can dig */
  private nearest (wanted: (tile: number, x: number, y: number) => boolean, unseen = false): Point | undefined {
    const { world, x: from, y: level } = this.game;
    let best: Point | undefined;
    let least = Infinity;
    world.tiles.forEach((tile, place) => {
      const [x, y] = [place % world.width, Math.floor(place / world.width)];
      const distance = Math.abs(x - from) + Math.abs(y - level) + 2 * Math.max(0, level - y); // up is harder
      if (distance < least && !this.avoid.has(place) && world.built[place] === 0 &&
        (unseen || this.seen?.[place] !== 0) && wanted(tile, x, y) && this.game.missing(x, y) === undefined) {
        best = { x, y };
        least = distance;
      }
    });
    return best;
  }

  private walk ({ x, y }: Point): void {
    this.game.holding = undefined; // or a tap in the open would build
    this.order({ x, y });
  }

  private dig (tile: Point): boolean {
    return this.order(tile);
  }

  /** Taps a tile and waits. One that doesn't get done is cancelled and left alone from then on. */
  private order ({ x, y }: Point): boolean {
    const { game } = this;
    const job = (): boolean => game.jobs.some((other) => other.x === x && other.y === y);
    const { woke } = this.counts;
    if (!job()) {
      game.tap(x, y);
    }
    // A lurker close by takes the tap, so there may be no job yet
    if (game.driving !== undefined && !job()) {
      this.tick();
      return true;
    }
    if (this.finish(() => !job()) || this.counts.woke > woke) {
      return true;
    }
    this.counts.unfinished++;
    this.avoid.add(y * game.world.width + x);
    if (job()) {
      game.tap(x, y);
    }
    return false;
  }

  /** Waits until done. Returns false if it's stuck, lost, or knocked out. */
  private finish (done: () => boolean): boolean {
    const { game } = this;
    const { woke } = this.counts;
    const began = game.clock;
    let changed = game.clock;
    let state = '';
    while (!done()) {
      const lost = this.tick().includes('lost');
      const now = `${game.x},${game.y},${game.world.changes}`;
      if (now !== state || game.driving !== undefined) {
        [state, changed] = [now, game.clock];
      }
      const red = game.jobs.length > 0 && game.jobs.every(({ blocked, route }) => blocked && route === undefined);
      if (lost || this.counts.woke > woke || red && game.work === undefined || game.clock - changed > STALL || game.clock - began > LONGEST) {
        for (const { x, y } of game.jobs) {
          game.tap(x, y);
        }
        return false;
      }
    }
    return this.counts.woke === woke;
  }

  private wait (seconds: number): void {
    for (const until = this.game.clock + seconds; this.game.clock < until;) {
      this.tick();
    }
  }

  /** A tenth of a second of play, and then a look around */
  private tick (): GameEvent[] {
    const { game } = this;
    const events: GameEvent[] = [];
    for (let i = 0; i < LOOK; i++) {
      const happened = game.step(STEP);
      this.check();
      for (const event of happened) {
        events.push(event);
        if (event === 'hurt' || event === 'woke' || event === 'bitten' || event === 'drove') {
          this.counts[event]++;
        } else if (event === 'won') {
          this.at.won = game.clock;
        }
      }
    }
    this.look();
    const near = game.creatures.list.find(({ walker, scared }) =>
      scared === 0 && Math.hypot(walker.x - game.x, walker.y - game.y) <= CLOSE && clear(game.world, game, walker));
    if (near !== undefined && game.driving === undefined) {
      game.tap(near.walker.x, near.walker.y);
    }
    if (game.clock - this.saved >= SAVES) {
      this.saved = game.clock;
      this.reload();
    }
    if (game.clock > LIMIT) {
      throw new GaveUp('out of time');
    }
    return events;
  }

  private check (): void {
    const { world, x, y, from, health, carried, creatures } = this.game;
    if (world.solid(x, y) || world.solid(from.x, from.y)) {
      this.fault('the digger is inside something solid');
    }
    if (creatures.list.some(({ walker }) => world.solid(walker.x, walker.y))) {
      this.fault('a creature is inside something solid');
    }
    if (!(health > 0 && health <= HEALTH)) {
      this.fault(`health is ${health}`);
    }
    for (const item of ITEM_NAMES) {
      if (!(carried[item] >= 0)) {
        this.fault(`${carried[item]} ${item} carried`);
      }
    }
  }

  private reload (): void {
    const save = this.game.save();
    if (!isDeepStrictEqual(Game.restore(save)?.save(), save)) {
      this.fault('a save restored and saved again is different');
    }
  }

  private fault (what: string): void {
    if (this.broken.length < 5) {
      this.broken.push(`${what} at ${this.game.clock.toFixed(2)} s, ${this.where}`);
    }
  }
}

export function play (seed: number, onlySeen = false): Result {
  const bot = new Bot(seed, onlySeen);
  let stuck: string | undefined;
  try {
    bot.play();
  } catch (error) {
    stuck = `${error instanceof GaveUp ? error.message : (error as Error).stack}; ${bot.where}`;
  }
  const { at, counts, climb, broken } = bot;
  return { seed, at, counts, climb, stuck, broken };
}

const time = (seconds: number | undefined): string =>
  seconds === undefined ? '-' : `${Math.floor(Math.round(seconds) / 60)}:${String(Math.round(seconds) % 60).padStart(2, '0')}`;

function line ({ seed, at, counts, climb, stuck, broken }: Result): string {
  return [
    `seed ${String(seed).padStart(3)}`,
    ...STAGES.map((stage) => `${stage} ${time(at[stage]).padStart(5)}`),
    ...COUNTS.map((count) => `${count} ${counts[count]}`),
    `up: ${CLIMB.map((name) => `${climb[name]} ${name}`).join(', ')}`,
    ...stuck === undefined ? [] : [`NOT FINISHED: ${stuck}`],
    ...broken.map((what) => `BROKEN: ${what}`)
  ].join('  ');
}

function row (name: string, values: Array<[value: number, seed: number]>, show: (value: number) => string): string {
  if (values.length === 0) {
    return `${name.padEnd(22)} none`;
  }
  const sorted = [...values].sort(([a], [b]) => a - b);
  const median = (sorted[Math.floor((sorted.length - 1) / 2)][0] + sorted[Math.ceil((sorted.length - 1) / 2)][0]) / 2;
  const [least, most] = [sorted[0], sorted[sorted.length - 1]];
  return `${name.padEnd(22)} ${show(median).padStart(6)}   ${show(least[0]).padStart(6)} (seed ${least[1]})`.padEnd(52) +
    ` ${show(most[0]).padStart(6)} (seed ${most[1]})`;
}

function summary (results: Result[]): string {
  const header = `${''.padEnd(22)} median   least             most`;
  const pairs = (value: (result: Result) => number | undefined): Array<[number, number]> =>
    results.flatMap((result): Array<[number, number]> => {
      const found = value(result);
      return found === undefined ? [] : [[found, result.seed]];
    });
  const number = (value: number): string => String(value);
  return [
    `${results.filter((result) => result.stuck === undefined).length} of ${results.length} seeds won, ${results.filter((result) => result.broken.length > 0).length} broke a rule`,
    '', 'When it was got, in minutes and seconds of play', header,
    ...STAGES.map((stage) => row(stage, pairs(({ at }) => at[stage]), time)),
    '', 'How long each stretch took', header,
    ...STAGES.map((stage, i) => row(`to ${stage}`, pairs(({ at }) => {
      const [from, to] = [i === 0 ? 0 : at[STAGES[i - 1]], at[stage]];
      return from === undefined || to === undefined ? undefined : to - from;
    }), time)),
    '', 'Times in a game', header,
    ...COUNTS.map((count) => row(count, pairs(({ counts }) => counts[count]), number)),
    '', 'Coming back up', header,
    ...CLIMB.map((name) => row(name, pairs(({ climb, at }) => at.won === undefined ? undefined : climb[name]), number))
  ].join('\n');
}

async function main (count: number, first: number, onlySeen: boolean): Promise<void> {
  const seeds = Array.from({ length: count }, (_, i) => first + i);
  const results: Result[] = [];
  let next = 0;
  let printed = 0;
  const workers = Math.max(1, Math.min(count, availableParallelism() - 1));
  const began = performance.now();
  await Promise.all(Array.from({ length: workers }, () => new Promise<void>((resolve, reject) => {
    const worker = new Worker(new URL(import.meta.url), { workerData: { onlySeen } });
    const send = (): void => { worker.postMessage(next < seeds.length ? seeds[next++] : undefined); };
    worker.on('message', (result: Result) => {
      results[result.seed - first] = result;
      while (results[printed] !== undefined) {
        console.log(line(results[printed++]));
      }
      send();
    });
    worker.on('error', reject);
    worker.on('exit', () => { resolve(); });
    send();
  })));
  console.log(`\n${summary(results)}`);
  console.error(`took ${((performance.now() - began) / 1000).toFixed(0)} s with ${workers} workers`);
}

if (!isMainThread && workerData?.onlySeen !== undefined) {
  parentPort?.on('message', (seed: number | undefined) => {
    if (seed === undefined) {
      parentPort?.close();
    } else {
      parentPort?.postMessage(play(seed, workerData.onlySeen));
    }
  });
} else if (import.meta.main) {
  const numbers = process.argv.slice(2).filter((arg) => arg !== '--seen').map(Number);
  await main(numbers[0] ?? 50, numbers[1] ?? 0, process.argv.includes('--seen'));
}
