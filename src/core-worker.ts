/** Runs the simulation away from the page, so that neither holds up the other */
import { TICKS_PER_SECOND, loadCore, type Order, type OrderKind, type Person, type Sim } from './core.ts';
import { Watch, type Area, type Piece } from './watch.ts';

/** From the page. The first has to be a start. */
export type Request =
  | { readonly type: 'start', readonly wasm: string, readonly seed: bigint }
  | { readonly type: 'watch', readonly area: Area }
  | { readonly type: 'order', readonly kind: OrderKind, readonly x: number, readonly y: number }
  | { readonly type: 'play', readonly on: boolean };

export interface News {
  readonly type: 'news'
  readonly tick: number
  readonly person: Person
  /** Chunks being watched that are new or have changed */
  readonly pieces: readonly Piece[]
  /** Worked out once a second, at the same ticks in every run, so that runs can be compared */
  readonly hash?: { readonly tick: number, readonly value: string }
}

/** To the page */
export type Reply = News | { readonly type: 'ordered', readonly order: Order } | { readonly type: 'failed', readonly why: string };

const TICK = 1000 / TICKS_PER_SECOND; // ms
const CATCH_UP = 5; // ticks at once. Any more that are owed are dropped.
const LOOKING = 8; // ms at a time, so that a big view can't hold up the ticks

let sim: Sim;
let watch: Watch;
let playing = true;
let due = 0; // when the next tick is
let timer: ReturnType<typeof setTimeout> | undefined;

const reply = (message: Reply, transfer: Transferable[] = []): void => { postMessage(message, { transfer }); };

/** Does whatever is due, tells the page, and arranges the next turn */
function turn (): void {
  clearTimeout(timer);
  const before = sim.now();
  let hash: News['hash'];
  while (playing && due <= performance.now()) {
    if (sim.now() - before === CATCH_UP) {
      due = performance.now() + TICK;
      break;
    }
    sim.tick();
    due += TICK;
    if (sim.now() % TICKS_PER_SECOND === 0) hash = { tick: sim.now(), value: sim.hash() };
  }

  const pieces: Piece[] = [];
  const enough = performance.now() + LOOKING;
  let more = false;
  for (const piece of watch.news()) {
    pieces.push(piece);
    more = performance.now() >= enough;
    if (more) break;
  }
  if (sim.now() !== before || pieces.length > 0) {
    reply({ type: 'news', tick: sim.now(), person: sim.person(1)!, pieces, hash }, pieces.flatMap(({ front, back }) => [front.buffer, back.buffer]));
  }
  if (more) timer = setTimeout(turn, 0);
  else if (playing) timer = setTimeout(turn, Math.max(0, due - performance.now()));
}

async function start (wasm: string, seed: bigint): Promise<void> {
  sim = (await loadCore(fetch(wasm))).start(seed);
  watch = new Watch(sim);
  due = performance.now() + TICK;
  reply({ type: 'news', tick: sim.now(), person: sim.person(1)!, pieces: [] });
}

let started: Promise<void> | undefined;

async function handle (request: Request): Promise<void> {
  if (request.type === 'start') started = start(request.wasm, request.seed);
  await started; // the rest wait for it, and stay in order
  switch (request.type) {
    case 'watch': watch.move(request.area); break;
    case 'order': {
      const order: Order = { tick: sim.now() + 1, person: 1, kind: request.kind, x: request.x, y: request.y };
      if (sim.order(order)) reply({ type: 'ordered', order });
      break;
    }
    case 'play':
      if (request.on && !playing) due = performance.now() + TICK;
      playing = request.on;
      break;
  }
  turn();
}

addEventListener('message', ({ data }: MessageEvent<Request>) => {
  handle(data).catch((error: unknown) => { reply({ type: 'failed', why: String(error) }); });
});
