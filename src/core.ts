/** The simulation, which is C++ in core/. This is the other side of core/wasm/exports.cpp. */
interface Exports {
  memory: WebAssembly.Memory
  _initialize? (): void
  sim_new (seed: bigint): number
  sim_free (sim: number): void
  sim_save (sim: number): number
  sim_saved (sim: number): number
  sim_room (size: number): number
  sim_load (): number
  sim_tick (sim: number, times: number): void
  sim_now (sim: number): bigint
  sim_order (sim: number, tick: bigint, person: number, kind: number, x: number, y: number): number
  sim_hash (sim: number): bigint
  sim_land_hash (sim: number, x: number, y: number, wide: number, tall: number): bigint
  sim_look (sim: number, x: number, y: number): number
  sim_changes (sim: number, x: number, y: number): number
  sim_person (sim: number, number: number): number
}

/** Tiles along each side of a chunk, as in core/src/chunk.hpp */
export const CHUNK = 32;
/** As in core/src/sim.hpp */
export const TICKS_PER_SECOND = 20;

// In the order of their numbers in core/src/sim.hpp
const ORDERS = ['walk', 'dig', 'stop', 'join', 'chest', 'unload'] as const;
const DOING = ['nothing', 'moving', 'digging'] as const;
export type OrderKind = typeof ORDERS[number];

export interface Point {
  readonly x: number
  readonly y: number
}

export interface Order extends Point {
  /** The tick it happens on, which has to be still to come */
  readonly tick: number
  /** Whose it is, by number, from 1. For a join or a chest it makes no difference. */
  readonly person: number
  readonly kind: OrderKind
}

export interface Person {
  readonly doing: typeof DOING[number]
  /** The tile they're in, or are moving out of */
  readonly at: Point
  /** The tile being moved into or dug */
  readonly to: Point
  /** How far through that they are, from 0 to 1 */
  readonly part: number
  /** How many ticks all of that takes, or 0 when doing nothing */
  readonly lasts: number
  readonly jobs: number
  /** How many things they have on them */
  readonly carrying: number
}

export interface Sim {
  tick (times?: number): void
  /** How many ticks there have been */
  now (): number
  /** Returns whether it was taken. One for a tick that has been is refused. */
  order (order: Order): boolean
  /** Everything the next tick depends on, as one number */
  hash (): string
  /** What the land is in a rectangle of chunks, as one number */
  landHash (x: number, y: number, wide: number, tall: number): string
  /** One chunk's tiles, row by row, straight from the simulation's memory: read them, but don't keep them */
  look (x: number, y: number): { readonly front: Uint8Array, readonly back: Uint8Array }
  /** How many times a chunk has been changed, to tell whether to look again */
  changes (x: number, y: number): number
  person (number: number): Person | undefined
  /** Everything needed to carry on later, exactly as if it had never stopped */
  save (): Uint8Array<ArrayBuffer>
  free (): void
}

export interface Core {
  start (seed: bigint): Sim
  /** Carries on from a save. Undefined if it's damaged, or from another version. */
  load (save: Uint8Array): Sim | undefined
}

/** What to type to have the lab run the same again */
export function labLine (seed: bigint, ticks: number, orders: readonly Order[]): string {
  const given = orders.map(({ tick, person, kind, x, y }) => ` ${tick}:${person}:${kind}:${x}:${y}`).join('');
  return `npm run lab -- run ${BigInt.asUintN(64, seed)} ${ticks}${given}`;
}

const hex = (hash: bigint): string => BigInt.asUintN(64, hash).toString(16).padStart(16, '0');

/** Loads core.wasm, from its bytes or from a fetch of it */
export async function loadCore (source: BufferSource | Promise<Response>): Promise<Core> {
  const imports = { env: { emscripten_notify_memory_growth () {} } };
  const { instance } = source instanceof Promise
    ? await WebAssembly.instantiateStreaming(source, imports)
    : await WebAssembly.instantiate(source, imports);
  const core = instance.exports as unknown as Exports;
  core._initialize?.();
  const wrap = (sim: number): Sim => {
    return {
      tick: (times = 1) => core.sim_tick(sim, times),
      now: () => Number(core.sim_now(sim)),
      order: ({ tick, person, kind, x, y }) => core.sim_order(sim, BigInt(tick), person, ORDERS.indexOf(kind), x, y) !== 0,
      hash: () => hex(core.sim_hash(sim)),
      landHash: (x, y, wide, tall) => hex(core.sim_land_hash(sim, x, y, wide, tall)),
      look: (x, y) => {
        const start = core.sim_look(sim, x, y);
        const tiles = CHUNK * CHUNK;
        return { front: new Uint8Array(core.memory.buffer, start, tiles), back: new Uint8Array(core.memory.buffer, start + tiles, tiles) };
      },
      changes: (x, y) => core.sim_changes(sim, x, y) >>> 0,
      person: number => {
        const start = core.sim_person(sim, number);
        if (start === 0) return undefined;
        const [doing, x, y, toX, toY, gone, lasts, jobs, carrying] = new Int32Array(core.memory.buffer, start, 9);
        const idle = doing === 0;
        return { doing: DOING[doing], at: { x, y }, to: { x: toX, y: toY }, part: idle ? 0 : gone / lasts, lasts: idle ? 0 : lasts, jobs, carrying };
      },
      save: () => {
        const size = core.sim_save(sim);
        return new Uint8Array(core.memory.buffer, core.sim_saved(sim), size).slice();
      },
      free: () => core.sim_free(sim)
    };
  };
  return {
    start: seed => wrap(core.sim_new(seed)),
    load: save => {
      const room = core.sim_room(save.length); // which can move the memory, so it's looked up after
      new Uint8Array(core.memory.buffer, room, save.length).set(save);
      const sim = core.sim_load();
      return sim === 0 ? undefined : wrap(sim);
    }
  };
}
