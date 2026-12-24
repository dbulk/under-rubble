/** Runs the simulation away from the page, so that neither holds up the other */
import { TICKS_PER_SECOND, loadCore, type Carried, type Order, type Person, type Plan, type Point, type Sim } from './core.ts';
import { Busywork } from './busywork.ts';
import { Playback } from './playback.ts';
import type { Scenario } from './scenario.ts';
import { Watch, type Area, type Piece } from './watch.ts';

/** From the page. The first has to be a start. */
export type Request =
  | { readonly type: 'start', readonly wasm: string, readonly seed: bigint, /** How many more to start with, who are kept busy */ readonly miners: number }
  /** Starts by playing a scenario, and pauses at the end of it */
  | { readonly type: 'replay', readonly wasm: string, readonly scenario: Scenario }
  | { readonly type: 'watch', readonly area: Area }
  | { readonly type: 'order' } & Omit<Order, 'tick'>
  /** Whose news to send, wherever they are */
  | { readonly type: 'choose', readonly person: number }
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
  | { readonly type: 'found', readonly at: Point }
  /** Every order given by then has been in the news */
  | { readonly type: 'kept', readonly tick: number, readonly hash: string }
  /** A scenario has been played, and it's paused. Changed is whether it was given any other orders on the way. */
  | { readonly type: 'ended', readonly tick: number, readonly hash: string, readonly changed: boolean }
  | { readonly type: 'failed', readonly why: string };

const TICK = 1000 / TICKS_PER_SECOND; // ms
const CATCH_UP = 250; // ms of ticks at once. Any more that are owed are dropped.
const FRAME = 1000 / 60; // ms. There's no use in telling the page more often.
const LOOKING = 8; // ms at a time, so that a big view can't hold up the ticks
const WORKING = 50; // ms of ticks at a time, when there are more to do, between showing how far it is

let sim: Sim;
let watch: Watch;
let busywork: Busywork;
let playback: Playback | undefined; // until the end of it
let changed = false; // that it was given other orders too
let speed = 1;
let orders: Order[] = []; // that the page hasn't been told of
let chosen = 1;
let untold = false; // that someone else was chosen
let playing = true;
let due = 0; // when the next tick is
let timer: ReturnType<typeof setTimeout> | undefined;

const reply = (message: Reply, transfer: Transferable[] = []): void => { postMessage(message, { transfer }); };

function give (order: Order): void {
  if (sim.order(order)) orders.push(order);
}

/** One tick. Returns the hash, when it's time for one. */
function advance (): News['hash'] {
  if (playback) playback.before();
  else busywork.give();
  sim.tick();
  const hash = regularHash();
  if (playback?.after()) {
    playback = undefined;
    playing = false;
    reply({ type: 'ended', tick: sim.now(), hash: sim.hash(), changed });
  }
  return hash;
}

function regularHash (): News['hash'] {
  return sim.now() % TICKS_PER_SECOND === 0 ? { tick: sim.now(), value: sim.hash() } : undefined;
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
  if (sim.now() !== before || pieces.length > 0 || orders.length > 0 || untold) {
    const crowd = watch.crowd();
    reply({ type: 'news', tick: sim.now(), crowd, chosen: { number: chosen, person: sim.person(chosen), plan: sim.plan(chosen), carried: sim.carried(chosen) }, orders, pieces, hash }, [crowd.buffer, ...pieces.flatMap(({ front, back }) => [front.buffer, back.buffer])]);
    orders = [];
    untold = false;
  }
  if (more || (playing && speed === Infinity)) timer = setTimeout(() => { turn(); }, 0);
  else if (playing) timer = setTimeout(() => { turn(); }, Math.max(FRAME, due - performance.now()));
}

function find (number: number): void {
  const person = sim.person(number);
  if (person !== undefined) reply({ type: 'found', at: person.at });
}

async function start (wasm: string, seed: bigint, miners: number, scenario?: Scenario): Promise<void> {
  sim = (await loadCore(fetch(wasm))).start(seed);
  watch = new Watch(sim);
  busywork = new Busywork(sim, miners, give, scenario !== undefined);
  if (scenario) playback = new Playback(sim, scenario, give);
  due = performance.now() + TICK;
  find(1);
}

let started: Promise<void> | undefined;

async function handle (request: Request): Promise<void> {
  if (request.type === 'start') started = start(request.wasm, request.seed, request.miners);
  if (request.type === 'replay') started = start(request.wasm, BigInt(request.scenario.seed), request.scenario.miners, request.scenario);
  await started; // the rest wait for it, and stay in order
  switch (request.type) {
    case 'watch': watch.move(request.area); break;
    case 'order':
      changed ||= playback !== undefined;
      give({ tick: sim.now() + 1, person: request.person, kind: request.kind, x: request.x, y: request.y, material: request.material });
      break;
    case 'choose':
      chosen = request.person;
      untold = true;
      break;
    case 'find': find(request.person); break;
    case 'play':
      if (request.on && !playing) due = performance.now() + TICK / speed;
      playing = request.on;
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
