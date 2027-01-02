/** Runs the simulation away from the page, so that neither holds up the other */
import { TICKS_PER_SECOND, loadCore, type Carried, type Food, type Order, type Person, type Plan, type Point, type Preview, type Refusal, type Role, type Room, type Sim, type Society, type Stack } from './core.ts';
import { joinCrowd, split, type Shares } from './crowd.ts';
import { keepNew, loadKept, type About, type Keeper } from './keeper.ts';
import { Playback } from './playback.ts';
import type { Scenario } from './scenario.ts';
import { Watch, type Area, type Piece } from './watch.ts';

/** From the page. The first has to be a start, a replay or an open. */
export type Request =
  | { readonly type: 'start', readonly wasm: string, readonly seed: bigint, /** How many more to start with */ readonly miners: number, /** How they're split among the roles */ readonly shares: Shares }
  /** Carries on with the world kept in the browser, if it has this seed and as many miners. With neither given, any
   * will do. Without one that fits, it starts one. */
  | { readonly type: 'open', readonly wasm: string, readonly seed?: bigint, readonly miners?: number, readonly shares: Shares }
  /** Starts by playing a scenario, and pauses at the end of it */
  | { readonly type: 'replay', readonly wasm: string, readonly scenario: Scenario }
  | { readonly type: 'watch', readonly area: Area }
  | { readonly type: 'order' } & Omit<Order, 'tick'>
  /** Gives a role to many at once. Any who can't have one, such as the dead, are left out. */
  | { readonly type: 'roles', readonly people: readonly number[], readonly role: Role }
  /** Whose news to send, wherever they are */
  | { readonly type: 'choose', readonly person: number }
  /** Which tile the mouse is over, to say what room it's in */
  | { readonly type: 'point', readonly at: Point | undefined }
  /** The order that's held over the world, to say what would come of it */
  | { readonly type: 'aim', readonly order: Omit<Order, 'tick'> | undefined }
  | { readonly type: 'find', readonly person: number }
  | { readonly type: 'play', readonly on: boolean }
  /** One tick, and no more until it's told to play */
  | { readonly type: 'step' }
  /** How many times faster than usual to play, or Infinity for as fast as it can */
  | { readonly type: 'speed', readonly times: number }
  /** Asks for the hash now, to go in a scenario */
  | { readonly type: 'keep' };

export interface News {
  readonly type: 'news'
  readonly tick: number
  /** Everyone in the chunks being watched, and the main chest, for readCrowd */
  readonly crowd: Int32Array<ArrayBuffer>
  /** Undefined if there's nobody with that number */
  readonly chosen: { readonly number: number, readonly person: Person | undefined, readonly plan: Plan | undefined, readonly carried: Carried | undefined }
  /** Everyone in the world, for readEveryone, about twice a second. And the roles given for the next tick, which they
   * don't have yet. */
  readonly everyone?: { readonly numbers: Int32Array<ArrayBuffer>, readonly soon: readonly Order[] }
  /** What's in the main chest, on screen or not */
  readonly chest: readonly Stack[]
  /** Worked out once a second of the world's time, and first when it opens */
  readonly food?: Food
  /** At the same times */
  readonly society?: Society
  /** The one the mouse is in */
  readonly room: Room | undefined
  /** What would come of the order being aimed, which is in it too */
  readonly aimed: Preview & { readonly order: Omit<Order, 'tick'> } | undefined
  /** Those given since the last news */
  readonly orders: readonly Order[]
  /** Chunks being watched that are new or have changed */
  readonly pieces: readonly Piece[]
  /** Worked out once a second, at the same ticks in every run, so that runs can be compared */
  readonly hash?: { readonly tick: number, readonly value: string }
}

/** To the page */
export type Reply =
  | News
  /** The answer to an open: which world it is, whether it's the one that was kept, and whether there was one that
   * couldn't be used */
  | { readonly type: 'opened', readonly about: About, readonly kept: boolean, readonly refused: boolean }
  /** The world isn't being kept in the browser, or since the last time, it is again */
  | { readonly type: 'keeping', readonly why?: string }
  | { readonly type: 'found', readonly at: Point }
  /** An order from the page can't be done, so it wasn't given */
  | { readonly type: 'refused', readonly order: Omit<Order, 'tick'>, readonly why: Refusal }
  /** Every order given by then has been in the news */
  | { readonly type: 'kept', readonly tick: number, readonly hash: string }
  /** A scenario has been played, and it's paused. Changed is whether it was given any other orders on the way. */
  | { readonly type: 'ended', readonly tick: number, readonly hash: string, readonly changed: boolean }
  | { readonly type: 'failed', readonly why: string };

const TICK = 1000 / TICKS_PER_SECOND; // ms
const CATCH_UP = 250; // ms of ticks at once. Any more that are owed are dropped.
const FRAME = 1000 / 60; // ms. There's no use in telling the page more often.
const LOOKING = 8; // ms at a time, so that a big view can't hold up the ticks
const KEEP = 10_000; // ms between saves, about the most that's lost if the page goes without warning
const EVERYONE = 500; // ms between telling the page of everyone in the world
const WORKING = 50; // ms of ticks at a time, when there are more to do, between showing how far it is

let sim: Sim;
let about: About;
let watch: Watch;
let keeper: Keeper | undefined; // none while a scenario plays, or if storage can't be used
let keptAt = 0; // when it was last told to save
let unkept = false; // that the last save failed
let given: Order[] = []; // every order. The keeper has this same list.
let playback: Playback | undefined; // until the end of it
let changed = false; // that it was given other orders too
let speed = 1;
let orders: Order[] = []; // that the page hasn't been told of
let chosen = 1;
let pointed: Point | undefined;
let aimed: Omit<Order, 'tick'> | undefined;
let foodAt = -Infinity; // the tick it was last worked out
let everyoneAt = { tick: -1, time: -Infinity }; // when the page was last told of them
let untold = false; // that someone else was chosen, or somewhere else pointed or aimed at
let playing = true;
let due = 0; // when the next tick is
let timer: ReturnType<typeof setTimeout> | undefined;

const reply = (message: Reply, transfer: Transferable[] = []): void => { postMessage(message, { transfer }); };

function give (order: Order): void {
  if (!sim.order(order)) return;
  orders.push(order);
  given.push(order);
}

/** Saves the world, without waiting for it */
function keep (): void {
  if (keeper === undefined) return;
  keptAt = performance.now();
  keeper.save().then(() => {
    if (unkept) reply({ type: 'keeping' });
    unkept = false;
  }, (error: unknown) => {
    if (!unkept) reply({ type: 'keeping', why: String(error) });
    unkept = true;
  });
}

/** Keeps this world from now on, in place of any that was */
async function keepThis (about: About): Promise<void> {
  try {
    keeper = await keepNew(about, sim, given);
    keep();
  } catch (error) {
    reply({ type: 'keeping', why: String(error) });
  }
}

/** One tick. Returns the hash, when it's time for one. */
function advance (): News['hash'] {
  playback?.before();
  sim.tick();
  const hash = regularHash();
  if (playback?.after()) {
    playback = undefined;
    playing = false;
    void keepThis(about);
    reply({ type: 'ended', tick: sim.now(), hash: sim.hash(), changed });
  }
  return hash;
}

function regularHash (): News['hash'] {
  return sim.now() % TICKS_PER_SECOND === 0 ? { tick: sim.now(), value: sim.hash() } : undefined;
}

/** Everyone, if it's time to tell the page, or they won't change again by themselves */
function everyone (): News['everyone'] {
  const tick = sim.now();
  const time = performance.now();
  if (orders.length === 0 && (tick === everyoneAt.tick || (playing && time - everyoneAt.time < EVERYONE))) return;
  everyoneAt = { tick, time };
  let first = given.length; // as they're in the order of their ticks
  while (first > 0 && given[first - 1].tick > tick) first--;
  return { numbers: sim.everyone(), soon: given.slice(first).filter(({ kind }) => kind === 'role') };
}

/** Does whatever is due, tells the page, and arranges the next turn. A step is a tick that's wanted
 * whether or not one is due. */
function turn (step = false): void {
  clearTimeout(timer);
  const before = sim.now();
  let hash = step ? advance() : undefined;
  const each = TICK / speed; // 0 at full speed, when one is always due
  const stop = performance.now() + WORKING;
  due = Math.max(due, performance.now() - CATCH_UP);
  while (playing && due <= performance.now()) {
    hash = advance() ?? hash;
    due += each;
    if (performance.now() >= stop) {
      due = performance.now() + each;
      break;
    }
  }

  const pieces: Piece[] = [];
  const enough = performance.now() + LOOKING;
  let more = false;
  for (const piece of watch.news()) {
    pieces.push(piece);
    more = performance.now() >= enough;
    if (more) break;
  }
  const all = everyone();
  if (sim.now() !== before || pieces.length > 0 || orders.length > 0 || untold || all) {
    const crowd = watch.crowd();
    const food = sim.now() - foodAt >= TICKS_PER_SECOND ? sim.food() : undefined;
    if (food) foodAt = sim.now();
    reply({ type: 'news', tick: sim.now(), crowd, chosen: { number: chosen, person: sim.person(chosen), plan: sim.plan(chosen), carried: sim.carried(chosen) }, everyone: all, chest: sim.chest(), food, society: food && sim.society(), room: pointed && sim.roomAt(pointed.x, pointed.y), aimed: aimed && { order: aimed, ...sim.preview({ ...aimed, tick: sim.now() + 1 }) }, orders, pieces, hash }, [crowd.buffer, ...all ? [all.numbers.buffer] : [], ...pieces.flatMap(({ front, back }) => [front.buffer, back.buffer])]);
    orders = [];
    untold = false;
  }
  if (sim.now() !== before && performance.now() - keptAt >= KEEP) keep();
  if (more || (playing && speed === Infinity)) timer = setTimeout(() => { turn(); }, 0);
  else if (playing) timer = setTimeout(() => { turn(); }, Math.max(FRAME, due - performance.now()));
}

function find (number: number): void {
  const person = sim.person(number);
  if (person !== undefined) reply({ type: 'found', at: person.at });
}

function begin (): void {
  watch = new Watch(sim);
  foodAt = -Infinity;
  everyoneAt = { tick: -1, time: -Infinity };
  due = performance.now() + TICK;
  find(1);
}

/** Has a new world's crowd join it */
function join (shares: Shares): void {
  joinCrowd(sim, about.miners, split(about.miners, shares), give);
}

async function start ({ wasm, seed, miners, shares }: Extract<Request, { type: 'start' }>): Promise<void> {
  sim = (await loadCore(fetch(wasm))).start(seed);
  about = { seed, miners };
  begin();
  join(shares);
  void keepThis(about);
}

async function replay (wasm: string, scenario: Scenario): Promise<void> {
  about = { seed: BigInt(scenario.seed), miners: scenario.miners };
  sim = (await loadCore(fetch(wasm))).start(about.seed);
  begin();
  playback = new Playback(sim, scenario, give);
}

async function open ({ wasm, seed, miners, shares }: Extract<Request, { type: 'open' }>): Promise<void> {
  const core = await loadCore(fetch(wasm));
  const any = seed === undefined && miners === undefined;
  let refused = false;
  let why: string | undefined;
  try {
    const kept = await loadKept(core, one => any || (one.seed === (seed ?? 1n) && one.miners === (miners ?? 0)));
    refused = kept === 'refused';
    if (kept !== undefined && kept !== 'refused') {
      ({ about, sim, keeper, orders: given } = kept);
      keptAt = performance.now();
      orders = [...given];
      reply({ type: 'opened', about, kept: true, refused });
      begin();
      return;
    }
  } catch (error) { // it may be fine another time, so it's left as it is
    why = String(error);
  }
  about = { seed: seed ?? 1n, miners: miners ?? 0 };
  sim = core.start(about.seed);
  reply({ type: 'opened', about, kept: false, refused });
  begin();
  join(shares);
  if (why === undefined) void keepThis(about);
  else reply({ type: 'keeping', why });
}

let started: Promise<void> | undefined;

async function handle (request: Request): Promise<void> {
  if (request.type === 'start') started = start(request);
  if (request.type === 'replay') started = replay(request.wasm, request.scenario);
  if (request.type === 'open') started = open(request);
  await started; // the rest wait for it, and stay in order
  switch (request.type) {
    case 'watch': watch.move(request.area); break;
    case 'order': {
      const { person, kind, x, y, material, size, role } = request;
      const order = { person, kind, x, y, material, size, role };
      const tick = sim.now() + 1;
      const { refused } = sim.preview({ ...order, tick });
      if (refused !== undefined) {
        reply({ type: 'refused', order, why: refused });
        break;
      }
      changed ||= playback !== undefined;
      give({ ...order, tick });
      break;
    }
    case 'roles': {
      const tick = sim.now() + 1;
      for (const person of request.people) {
        const order: Order = { tick, person, kind: 'role', x: 0, y: 0, role: request.role };
        if (sim.preview(order).refused === undefined) give(order);
      }
      changed ||= playback !== undefined;
      break;
    }
    case 'choose':
      chosen = request.person;
      untold = true;
      break;
    case 'point':
      pointed = request.at;
      untold = true;
      break;
    case 'aim':
      aimed = request.order;
      untold = true;
      break;
    case 'find': find(request.person); break;
    case 'play':
      if (request.on && !playing) due = performance.now() + TICK / speed;
      playing = request.on;
      if (!playing) keep(); // as the page may be about to close
      break;
    case 'step': playing = false; break;
    case 'speed':
      speed = request.times;
      due = performance.now() + TICK / speed;
      break;
  }
  turn(request.type === 'step');
  if (request.type === 'keep') reply({ type: 'kept', tick: sim.now(), hash: sim.hash() });
}

addEventListener('message', ({ data }: MessageEvent<Request>) => {
  handle(data).catch((error: unknown) => { reply({ type: 'failed', why: String(error) }); });
});
