import { CHUNK, TICKS_PER_SECOND, type Order, type Point, type Sim } from './core.ts';

const APART = 5; // tiles between them at the start
const TRIP = 3; // steps dug before going back to unload
const FURTHEST = 24; // steps in a staircase, before starting another
const REST = 2 * TICKS_PER_SECOND; // at least this long between orders, for anyone who can't do theirs

interface Stairs {
  readonly home: Point
  /** 1 for right, -1 for left */
  readonly way: number
  steps: number
  /** The tick from which more can be ordered */
  next: number
}

/**
 * Keeps a crowd digging and hauling, until they find things to do by themselves. Each digs a staircase down from
 * a chest, and brings back what they dig. It only gives orders, so a run can be copied and played back.
 */
export class Busywork {
  private readonly sim: Sim;
  private readonly count: number;
  private readonly order: (order: Order) => void;
  private readonly stairs = new Map<number, Stairs>();

  constructor (sim: Sim, count: number, order: (order: Order) => void) {
    this.sim = sim;
    this.count = count;
    this.order = order;
    for (let i = 0; i < count; i++) {
      const x = (i % 2 === 0 ? 1 : -1) * (Math.floor(i / 2) + 1) * APART;
      order({ tick: sim.now() + 1, person: 0, kind: 'join', x, y: ground(sim, x) - 1 });
    }
  }

  /** Orders more for anyone who has run out. Those who were there already, or joined since, aren't its to order. */
  give (): void {
    const tick = this.sim.now() + 1;
    for (let number = 2; number < 2 + this.count; number++) {
      const old = this.stairs.get(number);
      if (old !== undefined && tick < old.next) continue;
      const person = this.sim.person(number);
      if (person === undefined || person.jobs > 0 || person.doing !== 'nothing') continue;
      const give = (kind: Order['kind'], x: number, y: number) => { this.order({ tick, person: number, kind, x, y }); };

      let stairs = old;
      if (stairs === undefined || stairs.steps >= FURTHEST || !beside(person.at, stairs.home)) {
        const way = stairs === undefined ? (number % 2 === 0 ? 1 : -1) : -stairs.way;
        stairs = { home: person.at, way, steps: 0, next: 0 };
        this.stairs.set(number, stairs);
        give('chest', person.at.x, person.at.y);
      }
      const { home, way } = stairs;
      for (let i = 0; i < TRIP; i++) {
        const step = ++stairs.steps;
        give('dig', home.x + way * step, home.y + step - 1); // in case the ground rises
        give('dig', home.x + way * step, home.y + step);
      }
      give('unload', home.x, home.y);
      stairs.next = tick + REST;
    }
  }
}

/** Whether they got back to where they unload */
const beside = (at: Point, home: Point): boolean => Math.abs(at.x - home.x) <= 1 && Math.abs(at.y - home.y) <= 1;

/** The first row of ground in a column, past any tree */
function ground (sim: Sim, x: number): number {
  const [AIR, TRUNK] = [0, 7]; // as in core/src/tiles.hpp
  const chunkX = Math.floor(x / CHUNK);
  for (let chunkY = -4; ; chunkY++) { // higher than any hill
    const { front } = sim.look(chunkX, chunkY);
    for (let y = 0; y < CHUNK; y++) {
      const tile = front[y * CHUNK + x - chunkX * CHUNK];
      if (tile !== AIR && tile !== TRUNK) return chunkY * CHUNK + y;
    }
  }
}
