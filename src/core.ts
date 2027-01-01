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
  sim_save_start (sim: number): number
  sim_save_chunk (sim: number, x: number, y: number): number
  sim_changed (sim: number): number
  sim_load_parts (): number
  sim_tick (sim: number, times: number): void
  sim_now (sim: number): bigint
  sim_order (sim: number, tick: bigint, person: number, kind: number, x: number, y: number, material: number, wide: number, tall: number, role: number): number
  sim_preview (sim: number, tick: bigint, person: number, kind: number, x: number, y: number, material: number, wide: number, tall: number, role: number): number
  sim_hash (sim: number): bigint
  sim_land_hash (sim: number, x: number, y: number, wide: number, tall: number): bigint
  sim_look (sim: number, x: number, y: number): number
  sim_things (sim: number, x: number, y: number): number
  sim_piles (sim: number, x: number, y: number): number
  sim_enclosed (sim: number, x: number, y: number): number
  sim_changes (sim: number, x: number, y: number): number
  sim_person (sim: number, number: number): number
  sim_everyone (sim: number): number
  sim_plan (sim: number, number: number): number
  sim_carried (sim: number, number: number): number
  sim_chest (sim: number): number
  sim_food (sim: number): number
  sim_society (sim: number): number
  sim_crowd (sim: number, x: number, y: number, wide: number, tall: number): number
}

/** Tiles along each side of a chunk, as in core/src/chunk.hpp */
export const CHUNK = 32;
/** As in core/src/sim.hpp */
export const TICKS_PER_SECOND = 20;

/** Every kind of order and which parts of one it uses, the same and in the same order as in core/src/orders.hpp */
export const ORDERS = {
  walk: ['person', 'tile'],
  dig: ['person', 'tile'],
  stop: ['person'],
  join: ['tile'],
  unload: ['person'],
  place: ['person', 'tile', 'material'],
  clear: ['person', 'tile', 'size'],
  give: ['person', 'material'],
  make: ['person', 'material'],
  wall: ['person', 'tile', 'material'],
  fetch: ['person', 'material'],
  build: ['person', 'tile', 'material', 'size'],
  home: ['person', 'tile', 'material', 'size'],
  gather: ['person', 'material'],
  house: ['person', 'tile', 'material', 'size'],
  pick: ['person', 'tile'],
  role: ['person', 'role'],
  field: ['person', 'tile', 'size']
} as const satisfies Record<string, readonly ('person' | 'tile' | 'material' | 'size' | 'role')[]>;
export type OrderKind = keyof typeof ORDERS;
const KINDS = Object.keys(ORDERS) as OrderKind[];

/** In the order of their numbers in core/src/tiles.hpp. Those in THINGS are never in a tile, and a sapling is a fruit that was
 * planted and a sprout is grain, so nobody carries either. */
export const TILES = ['air', 'earth', 'stone', 'coal', 'copper', 'iron', 'granite', 'trunk', 'bedrock', 'ladder', 'bench', 'leaves', 'sapling', 'planks', 'door', 'bed', 'torch', 'hatch', 'fruit', 'sprout', 'grain'] as const;
export type Material = Exclude<typeof TILES[number], 'air'>;

/** In the order of their numbers in core/src/sim.hpp */
export const DOING = ['nothing', 'moving', 'digging', 'placing', 'crafting', 'sleeping', 'eating', 'dead'] as const;
export const JOBS = ['walk', 'dig', 'unload', 'place', 'clear', 'gather', 'craft', 'make', 'wall', 'fetch', 'build', 'home', 'hall', 'shaft', 'tunnel', 'steps', 'sleep', 'eat', 'pick', 'field', 'level'] as const;
/** In the order of their numbers in core/src/tools.hpp. Each but the first is a pickaxe. */
export const TOOLS = ['hands', 'stone', 'copper', 'iron'] as const;

/** What people need for themselves, in the order of their numbers in core/src/needs.hpp: the kind of job that meets each,
 * and the ways to, best first */
export const NEEDS = {
  tiredness: { job: 'sleep', ways: ['house-bed', 'bed', 'house', 'ground'] },
  hunger: { job: 'eat', ways: ['grain', 'chest-grain', 'bag-grain', 'fruit', 'chest-fruit', 'bag-fruit'] }
} as const satisfies Record<string, { readonly job: typeof JOBS[number], readonly ways: readonly string[] }>;
export type Need = keyof typeof NEEDS;
const NEED_NAMES = Object.keys(NEEDS) as Need[];

/** What someone does by themselves, in the order of their numbers in core/src/orders.hpp. core/src/roles.hpp has what each
 * cares about. */
export const ROLES = ['none', 'builder', 'miner', 'farmer'] as const;
export type Role = typeof ROLES[number];

/** Why an order can't be done, in the order of their numbers in core/src/orders.hpp, which says what each means */
export const REFUSALS = ['none', 'late', 'unknown', 'person', 'material', 'small', 'large', 'far', 'solid', 'chest', 'role'] as const;
export type Refusal = Exclude<typeof REFUSALS[number], 'none'>;

/** What can be stood on, and so can be a wall */
export const SOLIDS = ['earth', 'stone', 'coal', 'copper', 'iron', 'granite', 'planks'] as const satisfies readonly Material[];

/** What can be gathered */
export const GATHERED = ['earth', 'stone', 'coal', 'copper', 'iron', 'granite', 'trunk'] as const satisfies readonly Material[];

/** What can be on someone, and so can be given and placed */
export const CARRIED = TILES.filter(tile => tile !== 'air' && tile !== 'sapling' && tile !== 'sprout');

/** What there's a recipe for, in the order of core/src/recipes.hpp, which has what each takes */
export const RECIPES = ['ladder', 'planks', 'bench', 'door', 'bed', 'torch', 'hatch'] as const satisfies readonly Material[];

export interface Point {
  readonly x: number
  readonly y: number
}

/** Tiles along each side of a size, at most, as in core/src/orders.hpp */
export const LONGEST_SIDE = 64;

/** How many tiles each thing takes up, as in core/src/tiles.hpp */
export const THINGS = {
  door: { wide: 1, tall: 2 },
  bed: { wide: 2, tall: 1 },
  torch: { wide: 1, tall: 1 }
} as const satisfies Partial<Record<Material, Size>>;

/** Something put in the world that isn't a tile, with x and y at the bottom left of what it takes up */
export interface Thing extends Point {
  readonly what: keyof typeof THINGS
}

/** Things that lie loose in a tile */
export interface Pile extends Point {
  readonly what: Material
  readonly count: number
}

/** Somewhere with walls all around and behind, and a door or a hatch */
export interface Room {
  readonly doors: number
  readonly hatches: number
  readonly beds: number
  readonly torches: number
  readonly tiles: readonly Point[]
}

/** In tiles, each from 1 to LONGEST_SIDE */
export interface Size {
  readonly wide: number
  readonly tall: number
}

export interface Order extends Point {
  /** The tick it happens on, which has to be still to come */
  readonly tick: number
  /** Whose it is, by number, from 1. For a join it makes no difference. */
  readonly person: number
  readonly kind: OrderKind
  /** Only for a kind that takes one */
  readonly material?: Material
  /** Only for a kind that takes one, which has x and y at its top left */
  readonly size?: Size
  /** Only for a kind that takes one */
  readonly role?: Role
}

/** What would come of an order, as things are now */
export interface Preview {
  /** Undefined if it can be done, as far as can be told */
  readonly refused: Refusal | undefined
  /** The bottom left of where the door would go, for one that builds a room */
  readonly door: Point | undefined
  /** Where the hatch would, for one of two floors */
  readonly hatch: Point | undefined
}

export interface Person {
  /** From 1, and never anyone else's */
  readonly number: number
  readonly doing: typeof DOING[number]
  /** The tile they're in, or are moving out of */
  readonly at: Point
  /** The tile being moved into, dug or placed */
  readonly to: Point
  /** How far through that they are, from 0 to 1 */
  readonly part: number
  /** How many ticks all of that takes, or 0 when doing nothing */
  readonly lasts: number
  readonly jobs: number
  /** How many things they have on them */
  readonly carrying: number
  readonly tool: typeof TOOLS[number]
  readonly role: Role
  /** How much of each need they have, as a percentage of what has them put off what they're doing to see to it */
  readonly needs: Readonly<Record<Need, number>>
}

/** Something in a person's queue to do */
export interface Job extends Point {
  readonly kind: typeof JOBS[number]
  /** What to place, make, fetch, gather, pick up or build with */
  readonly material?: Material
  /** How much to clear or build, with x and y at its top left */
  readonly size?: Size
  /** For one that meets a need, which of its ways it is */
  readonly way?: typeof NEEDS[Need]['ways'][number]
}

/** What someone means to do */
export interface Plan {
  /** The rest of the way to the first job, as far as they've worked it out, next step first. When that's to dig,
   * some of it may still be solid. */
  readonly path: readonly Point[]
  /** The one they're on first */
  readonly jobs: readonly Job[]
  /** About the fewest steps there have been left to what they're digging towards. Undefined when they aren't. */
  readonly closest: number | undefined
  /** How many times they've looked for a way since without getting closer. They give up after a few. */
  readonly tries: number
  /** How many ticks they've waited for someone in the way of a tile they're to place */
  readonly waited: number
  /** How many tiles away they see when they dig, each way */
  readonly sight: number
  /** How many percent longer work takes them, as they're tired, say */
  readonly slower: number
  /** The last goal they gave up on, if there was one */
  readonly gaveUp?: GaveUp
}

export interface GaveUp extends Point {
  readonly tick: number
  readonly goal: Job['kind']
  /** What they couldn't get for it. Undefined when they had what it took, and still got no further. */
  readonly lacks: Material | undefined
}

/** Some of one material */
export interface Stack {
  readonly material: Material
  readonly count: number
}

/** What someone digs rock with, until it breaks */
export interface Pickaxe {
  readonly tool: Exclude<typeof TOOLS[number], 'hands'>
  /** How many more tiles of rock it will dig */
  readonly uses: number
  /** How many it did when it was new */
  readonly lasts: number
}

/** What someone has on them */
export interface Carried {
  /** How many they have, in use or not */
  readonly slots: number
  /** How many things fit in one slot */
  readonly holds: number
  /** This takes up a slot too */
  readonly pickaxe: Pickaxe | undefined
  /** The rest of the slots in use. A material can be in several, once one is full. */
  readonly stacks: readonly Stack[]
}

/** The food there is, and how long it will do */
export interface Food {
  /** How many are alive */
  readonly people: number
  readonly dead: number
  /** How much there is to eat in the main chest, in bags, and on the ground around the chest */
  readonly stored: number
  readonly carried: number
  readonly lying: number
  /** In how many ticks the first of them dies, if there's never any more. Undefined if there's nobody left. */
  readonly lasts: number | undefined
}

/** What people go by when they choose what to do */
export interface Society {
  /** How many are alive */
  readonly people: number
  readonly beds: number
  /** How many more there will be, once every goal that someone is on is done */
  readonly bedsComing: number
}

export interface Chest {
  readonly at: Point
  /** How many things are in it */
  readonly holding: number
}

/** Who and what is in part of the world */
export interface Crowd {
  readonly people: readonly Person[]
  /** The main chest, if it's there */
  readonly chest: Chest | undefined
}

/** A chunk that isn't as it was made */
export interface Changed extends Point {
  /** How many times it has been changed */
  readonly changes: number
}

export interface Sim {
  tick (times?: number): void
  /** How many ticks there have been */
  now (): number
  /** Returns whether it was taken. One for a tick that has been is refused. */
  order (order: Order): boolean
  /** What would come of it, without giving it. Some that order() takes can be told here to do nothing when their tick comes. */
  preview (order: Order): Preview
  /** Everything the next tick depends on, as one number */
  hash (): string
  /** What the land is in a rectangle of chunks, as one number */
  landHash (x: number, y: number, wide: number, tall: number): string
  /** One chunk's tiles, row by row, straight from the simulation's memory: read them, but don't keep them */
  look (x: number, y: number): { readonly front: Uint8Array, readonly back: Uint8Array }
  /** The things with their bottom left in a chunk */
  things (x: number, y: number): Thing[]
  /** What lies loose in a chunk */
  piles (x: number, y: number): Pile[]
  /** The room that a tile is in, if it's in one */
  roomAt (x: number, y: number): Room | undefined
  /** How many times a chunk or what's in it has been changed, to tell whether to look again */
  changes (x: number, y: number): number
  person (number: number): Person | undefined
  /** Everyone there has ever been, by number, as numbers that are quick to send. readEveryone reads them. It goes through
   * them all, so it's to ask now and then. */
  everyone (): Int32Array<ArrayBuffer>
  plan (number: number): Plan | undefined
  carried (number: number): Carried | undefined
  /** What's in the main chest, wherever it is: each material there is any of, in the order of TILES */
  chest (): Stack[]
  /** It goes through everyone, so it's to ask now and then */
  food (): Food
  society (): Society
  /** Everyone in a rectangle of chunks, and the main chest, as numbers that are quick to send. readCrowd reads them. */
  crowd (x: number, y: number, wide: number, tall: number): Int32Array<ArrayBuffer>
  /** Everything needed to carry on later, exactly as if it had never stopped */
  save (): Uint8Array<ArrayBuffer>
  /** The same in parts, so that only the chunks that changed since the last one need keeping again: the start, and
   * then each chunk in changed(). Nothing in them shows whether they've been damaged. */
  saveStart (): Uint8Array<ArrayBuffer>
  saveChunk (x: number, y: number): Uint8Array<ArrayBuffer>
  /** Where the chunks are that have been changed, in the order loadParts needs them */
  changed (): Changed[]
  free (): void
}

export interface Core {
  start (seed: bigint): Sim
  /** Carries on from a save. Undefined if it's damaged, or from another version. */
  load (save: Uint8Array): Sim | undefined
  /** The same for one in parts: the start, then every chunk in order */
  loadParts (parts: readonly Uint8Array[]): Sim | undefined
}

const LONGEST = 4000; // characters that are still easy to paste as one line

/** As the lab reads one */
export const labOrder = ({ tick, person, kind, x, y, material, size, role }: Order): string =>
  [tick, person, kind, x, y, ...size === undefined ? [] : [size.wide, size.tall], ...material === undefined ? [] : [material], ...role === undefined ? [] : [role]].join(':');

/** What to type to have the lab run the same again. A long run is given as a file, as a shell can't take it all in
 * one line. */
export function labLine (seed: bigint, ticks: number, orders: readonly Order[]): string {
  const run = `npm run lab -- run ${BigInt.asUintN(64, seed)} ${ticks}`;
  const given = orders.map(labOrder);
  const line = [run, ...given].join(' ');
  return line.length <= LONGEST ? line : [`${run} - << END`, ...given, 'END', ''].join('\n');
}

const hex = (hash: bigint): string => BigInt.asUintN(64, hash).toString(16).padStart(16, '0');

const PERSON_START = 12; // numbers, before the needs
const EACH_PERSON = PERSON_START + NEED_NAMES.length;
const THE_CHEST = 3;
const EACH_CHANGED = 3;
const EACH_THING = 3;
const EACH_PILE = 4;
const ROOM_START = 5; // numbers, before the tiles

/** As describe() in core/wasm/exports.cpp writes them */
function readPerson (numbers: Int32Array, start: number): Person {
  const [number, doing, x, y, toX, toY, gone, lasts, jobs, carrying, tool, role] = numbers.subarray(start, start + EACH_PERSON);
  const idle = doing === 0;
  return { number, doing: DOING[doing], at: { x, y }, to: { x: toX, y: toY }, part: idle ? 0 : gone / lasts, lasts: idle ? 0 : lasts, jobs, carrying, tool: TOOLS[tool], role: ROLES[role], needs: Object.fromEntries(NEED_NAMES.map((need, i) => [need, numbers[start + PERSON_START + i]])) as Record<Need, number> };
}

const PLAN_START = 12; // numbers, before the steps
const EACH_STEP = 2;
const EACH_JOB = 7;

/** As sim_plan() in core/wasm/exports.cpp writes it */
function readPlan (memory: ArrayBuffer, start: number): Plan {
  const [steps, jobs, closest, tries, waited, sight, tick, goal, left, top, lacks, slower] = new Int32Array(memory, start, PLAN_START);
  const what = TILES[lacks];
  const after = PLAN_START + steps * EACH_STEP;
  const numbers = new Int32Array(memory, start, after + jobs * EACH_JOB);
  return {
    path: Array.from({ length: steps }, (_, i) => {
      const [x, y] = numbers.subarray(PLAN_START + i * EACH_STEP);
      return { x, y };
    }),
    jobs: Array.from({ length: jobs }, (_, i) => {
      const [number, x, y, tile, wide, tall, way] = numbers.subarray(after + i * EACH_JOB);
      const material = TILES[tile];
      const kind = JOBS[number];
      const need = Object.values(NEEDS).find(({ job }) => job === kind);
      return { kind, x, y, ...material === 'air' ? {} : { material }, ...wide === 0 ? {} : { size: { wide, tall } }, ...need === undefined ? {} : { way: need.ways[way] } };
    }),
    closest: closest < 0 ? undefined : closest,
    tries,
    waited,
    sight,
    slower,
    ...tick === 0 ? {} : { gaveUp: { tick, goal: JOBS[goal], x: left, y: top, lacks: what === 'air' ? undefined : what } }
  };
}

const CARRIED_START = 6; // numbers, before the stacks
const EACH_STACK = 2;

/** As sim_carried() in core/wasm/exports.cpp writes it */
function readCarried (memory: ArrayBuffer, start: number): Carried {
  const [slots, holds, which, uses, lasts, used] = new Int32Array(memory, start, CARRIED_START);
  const numbers = new Int32Array(memory, start, CARRIED_START + used * EACH_STACK);
  const tool = TOOLS[which];
  return {
    slots,
    holds,
    pickaxe: tool === 'hands' ? undefined : { tool, uses, lasts },
    stacks: Array.from({ length: used }, (_, i) => {
      const [tile, count] = numbers.subarray(CARRIED_START + i * EACH_STACK);
      return { material: TILES[tile] as Material, count };
    })
  };
}

export function readCrowd (numbers: Int32Array): Crowd {
  const [people, chest] = numbers;
  const after = 2 + people * EACH_PERSON;
  return {
    people: Array.from({ length: people }, (_, i) => readPerson(numbers, 2 + i * EACH_PERSON)),
    chest: chest === 0 ? undefined : { at: { x: numbers[after], y: numbers[after + 1] }, holding: numbers[after + 2] }
  };
}

export function readEveryone (numbers: Int32Array): Person[] {
  return Array.from({ length: numbers[0] }, (_, i) => readPerson(numbers, 1 + i * EACH_PERSON));
}

/** An order as sim_order() and sim_preview() take one */
const numbersOf = ({ tick, person, kind, x, y, material, size, role }: Order) =>
  [BigInt(tick), person, KINDS.indexOf(kind), x, y, TILES.indexOf(material ?? 'air'), size?.wide ?? 0, size?.tall ?? 0, ROLES.indexOf(role ?? 'none')] as const;

/** Loads core.wasm, from its bytes or from a fetch of it */
export async function loadCore (source: BufferSource | Promise<Response>): Promise<Core> {
  const imports = { env: { emscripten_notify_memory_growth () {} } };
  const { instance } = source instanceof Promise
    ? await WebAssembly.instantiateStreaming(source, imports)
    : await WebAssembly.instantiate(source, imports);
  const core = instance.exports as unknown as Exports;
  core._initialize?.();
  const wrap = (sim: number): Sim => {
    // Where it is may move while it's written, so it's looked up after
    const saved = (size: number) => new Uint8Array(core.memory.buffer, core.sim_saved(sim), size).slice();
    return {
      tick: (times = 1) => core.sim_tick(sim, times),
      now: () => Number(core.sim_now(sim)),
      order: order => core.sim_order(sim, ...numbersOf(order)) !== 0,
      preview: order => {
        const [why, hasDoor, x, y, hasHatch, hatchX, hatchY] = new Int32Array(core.memory.buffer, core.sim_preview(sim, ...numbersOf(order)), 7);
        const refused = REFUSALS[why];
        return { refused: refused === 'none' ? undefined : refused, door: hasDoor === 0 ? undefined : { x, y }, hatch: hasHatch === 0 ? undefined : { x: hatchX, y: hatchY } };
      },
      hash: () => hex(core.sim_hash(sim)),
      landHash: (x, y, wide, tall) => hex(core.sim_land_hash(sim, x, y, wide, tall)),
      look: (x, y) => {
        const start = core.sim_look(sim, x, y);
        const tiles = CHUNK * CHUNK;
        return { front: new Uint8Array(core.memory.buffer, start, tiles), back: new Uint8Array(core.memory.buffer, start + tiles, tiles) };
      },
      things: (x, y) => {
        const start = core.sim_things(sim, x, y);
        const [count] = new Int32Array(core.memory.buffer, start, 1);
        const numbers = new Int32Array(core.memory.buffer, start, 1 + count * EACH_THING);
        return Array.from({ length: count }, (_, i) => {
          const [what, x, y] = numbers.subarray(1 + i * EACH_THING);
          return { what: TILES[what] as Thing['what'], x, y };
        });
      },
      piles: (x, y) => {
        const start = core.sim_piles(sim, x, y);
        const [count] = new Int32Array(core.memory.buffer, start, 1);
        const numbers = new Int32Array(core.memory.buffer, start, 1 + count * EACH_PILE);
        return Array.from({ length: count }, (_, i) => {
          const [what, x, y, many] = numbers.subarray(1 + i * EACH_PILE);
          return { what: TILES[what] as Material, x, y, count: many };
        });
      },
      roomAt: (x, y) => {
        const start = core.sim_enclosed(sim, x, y);
        if (start === 0) return undefined;
        const [doors, hatches, beds, torches, count] = new Int32Array(core.memory.buffer, start, ROOM_START);
        const numbers = new Int32Array(core.memory.buffer, start, ROOM_START + count * 2);
        return { doors, hatches, beds, torches, tiles: Array.from({ length: count }, (_, i) => ({ x: numbers[ROOM_START + i * 2], y: numbers[ROOM_START + i * 2 + 1] })) };
      },
      changes: (x, y) => core.sim_changes(sim, x, y) >>> 0,
      person: number => {
        const start = core.sim_person(sim, number);
        return start === 0 ? undefined : readPerson(new Int32Array(core.memory.buffer, start, EACH_PERSON), 0);
      },
      everyone: () => {
        const start = core.sim_everyone(sim);
        const [people] = new Int32Array(core.memory.buffer, start, 1);
        return new Int32Array(core.memory.buffer, start, 1 + people * EACH_PERSON).slice();
      },
      plan: number => {
        const start = core.sim_plan(sim, number);
        return start === 0 ? undefined : readPlan(core.memory.buffer, start);
      },
      carried: number => {
        const start = core.sim_carried(sim, number);
        return start === 0 ? undefined : readCarried(core.memory.buffer, start);
      },
      chest: () => {
        const counts = new Int32Array(core.memory.buffer, core.sim_chest(sim), TILES.length);
        return TILES.flatMap((material, i) => material === 'air' || counts[i] === 0 ? [] : [{ material, count: counts[i] }]);
      },
      food: () => {
        const [people, dead, stored, carried, lying, lasts] = new Int32Array(core.memory.buffer, core.sim_food(sim), 6);
        return { people, dead, stored, carried, lying, lasts: lasts < 0 ? undefined : lasts };
      },
      society: () => {
        const [people, beds, bedsComing] = new Int32Array(core.memory.buffer, core.sim_society(sim), 3);
        return { people, beds, bedsComing };
      },
      crowd: (x, y, wide, tall) => {
        const start = core.sim_crowd(sim, x, y, wide, tall);
        const [people, chest] = new Int32Array(core.memory.buffer, start, 2);
        return new Int32Array(core.memory.buffer, start, 2 + people * EACH_PERSON + chest * THE_CHEST).slice();
      },
      save: () => saved(core.sim_save(sim)),
      saveStart: () => saved(core.sim_save_start(sim)),
      saveChunk: (x, y) => saved(core.sim_save_chunk(sim, x, y)),
      changed: () => {
        const start = core.sim_changed(sim);
        const [count] = new Int32Array(core.memory.buffer, start, 1);
        const numbers = new Int32Array(core.memory.buffer, start, 1 + count * EACH_CHANGED);
        return Array.from({ length: count }, (_, i) => {
          const [x, y, changes] = numbers.subarray(1 + i * EACH_CHANGED);
          return { x, y, changes: changes >>> 0 };
        });
      },
      free: () => core.sim_free(sim)
    };
  };
  const put = (parts: readonly Uint8Array[]): void => {
    const size = parts.reduce((sum, { length }) => sum + length, 0);
    const room = core.sim_room(size); // which can move the memory, so it's looked up after
    const incoming = new Uint8Array(core.memory.buffer, room, size);
    let at = 0;
    for (const part of parts) {
      incoming.set(part, at);
      at += part.length;
    }
  };
  const loaded = (sim: number) => sim === 0 ? undefined : wrap(sim);
  return {
    start: seed => wrap(core.sim_new(seed)),
    load: save => {
      put([save]);
      return loaded(core.sim_load());
    },
    loadParts: parts => {
      put(parts);
      return loaded(core.sim_load_parts());
    }
  };
}
