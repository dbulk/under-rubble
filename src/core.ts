/** The simulation, which is C++ in core/. This is the other side of core/wasm/exports.cpp. */
interface Exports {
  memory: WebAssembly.Memory
  _initialize? (): void
  sim_new (seed: bigint): number
  sim_free (sim: number): void
  sim_tick (sim: number, times: number): void
  sim_place (sim: number, x: number, y: number): void
  sim_hash (sim: number): bigint
  sim_tiles (sim: number): number
  sim_size (): number
}

export interface Sim {
  readonly size: number
  tick (times?: number): void
  place (x: number, y: number): void
  hash (): string
  /** The tiles as they are now, straight from the simulation's memory: read them, but don't keep them */
  tiles (): Uint8Array
  free (): void
}

export type NewSim = (seed: bigint) => Sim;

/** Loads core.wasm, from its bytes or from a fetch of it */
export async function loadCore (source: BufferSource | Promise<Response>): Promise<NewSim> {
  const imports = { env: { emscripten_notify_memory_growth () {} } };
  const { instance } = source instanceof Promise
    ? await WebAssembly.instantiateStreaming(source, imports)
    : await WebAssembly.instantiate(source, imports);
  const core = instance.exports as unknown as Exports;
  core._initialize?.();
  const size = core.sim_size();
  return seed => {
    const sim = core.sim_new(seed);
    return {
      size,
      tick: (times = 1) => core.sim_tick(sim, times),
      place: (x, y) => core.sim_place(sim, x, y),
      hash: () => BigInt.asUintN(64, core.sim_hash(sim)).toString(16).padStart(16, '0'),
      tiles: () => new Uint8Array(core.memory.buffer, core.sim_tiles(sim), size * size),
      free: () => core.sim_free(sim)
    };
  };
}
