/** The simulation, which is C++ in core/. This is the other side of core/wasm/exports.cpp. */
interface Exports {
  memory: WebAssembly.Memory
  _initialize? (): void
  world_new (seed: bigint): number
  world_free (world: number): void
  world_set (world: number, x: number, y: number, tile: number, who: number): void
  world_hash (world: number): bigint
  world_land_hash (world: number, x: number, y: number, wide: number, tall: number): bigint
  world_look (world: number, x: number, y: number): number
}

/** Tiles along each side of a chunk, as in core/src/chunk.hpp */
export const CHUNK = 32;

export interface World {
  /** Digs or builds a tile. Who did it is their number, from 1. */
  set (x: number, y: number, tile: number, who: number): void
  /** Everything that has changed, as one number */
  hash (): string
  /** What the land is in a rectangle of chunks, as one number */
  landHash (x: number, y: number, wide: number, tall: number): string
  /** One chunk's tiles, row by row, straight from the simulation's memory: read them, but don't keep them */
  look (x: number, y: number): { readonly front: Uint8Array, readonly back: Uint8Array }
  free (): void
}

export type NewWorld = (seed: bigint) => World;

const hex = (hash: bigint): string => BigInt.asUintN(64, hash).toString(16).padStart(16, '0');

/** Loads core.wasm, from its bytes or from a fetch of it */
export async function loadCore (source: BufferSource | Promise<Response>): Promise<NewWorld> {
  const imports = { env: { emscripten_notify_memory_growth () {} } };
  const { instance } = source instanceof Promise
    ? await WebAssembly.instantiateStreaming(source, imports)
    : await WebAssembly.instantiate(source, imports);
  const core = instance.exports as unknown as Exports;
  core._initialize?.();
  return seed => {
    const world = core.world_new(seed);
    return {
      set: (x, y, tile, who) => core.world_set(world, x, y, tile, who),
      hash: () => hex(core.world_hash(world)),
      landHash: (x, y, wide, tall) => hex(core.world_land_hash(world, x, y, wide, tall)),
      look: (x, y) => {
        const start = core.world_look(world, x, y);
        const tiles = CHUNK * CHUNK;
        return { front: new Uint8Array(core.memory.buffer, start, tiles), back: new Uint8Array(core.memory.buffer, start + tiles, tiles) };
      },
      free: () => core.world_free(world)
    };
  };
}
