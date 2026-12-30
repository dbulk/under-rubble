import { CHUNK, TICKS_PER_SECOND, TILES, type Order, type Point, type Sim } from './core.ts';

export const APART = 5; // tiles between them at the start
const AT_ONCE = 3; // steps ordered at a time
const CLEAR = 4 * APART; // tiles to go from a room, for anyone with no stairs to go back to
const REST = 2 * TICKS_PER_SECOND; // at least this long between orders, for anyone who can't do theirs

interface Stairs {
  readonly top: Point
  /** 1 for right, -1 for left */
  readonly way: number
  steps: number
  /** The tick from which more can be ordered */
  next: number
}

/**
 * Keeps a crowd digging, until they find things to do by themselves. Each digs a staircase down from where they
 * start, and sees to it themselves when their bag is full. It only gives orders, so a run can be copied and played back.
 */
export class Busywork {
  private readonly sim: Sim;
  private readonly count: number;
  private readonly order: (order: Order) => void;
  private readonly stairs = new Map<number, Stairs>();

  /** With `joined`, they're here already, as numbers 2 and up */
  constructor (sim: Sim, count: number, order: (order: Order) => void, joined = false) {
    this.sim = sim;
    this.count = count;
    this.order = order;
    if (joined) return;
    for (let i = 0; i < count; i++) {
      const x = (i % 2 === 0 ? 1 : -1) * (Math.floor(i / 2) + 1) * APART;
      order({ tick: sim.now() + 1, person: 0, kind: 'join', x, y: ground(sim, x) - 1 });
    }
  }

  /** Orders more for anyone who has run out. Those with a role find things to do by themselves,
   * and those who were there already, or joined since, aren't its to order. */
  give (): void {
    const tick = this.sim.now() + 1;
    for (let number = 2; number < 2 + this.count; number++) {
      const old = this.stairs.get(number);
      if (old !== undefined && tick < old.next) continue;
      const person = this.sim.person(number);
      if (person === undefined || person.jobs > 0 || person.doing !== 'nothing' || person.role !== 'none') continue;
      const give = (kind: Order['kind'], x: number, y: number) => { this.order({ tick, person: number, kind, x, y }); };

      if ((old === undefined || !atBottom(person.at, old)) && byRoom(this.sim, person.at)) {
        // They've been building, and new stairs from here would go through the wall
        if (old === undefined) {
          const x = person.at.x + (person.at.x < 0 ? 1 : -1) * CLEAR; // towards the chest
          give('walk', x, ground(this.sim, x) - 1);
        } else {
          give('walk', old.top.x + old.way * old.steps, old.top.y + old.steps);
          old.next = tick + REST;
        }
        continue;
      }
      let stairs = old;
      if (stairs === undefined || !atBottom(person.at, stairs)) { // so something was in the way
        const way = stairs === undefined ? (number % 2 === 0 ? 1 : -1) : -stairs.way;
        stairs = { top: person.at, way, steps: 0, next: 0 };
        this.stairs.set(number, stairs);
      }
      const { top, way } = stairs;
      for (let i = 0; i < AT_ONCE; i++) {
        const step = ++stairs.steps;
        give('dig', top.x + way * step, top.y + step - 1); // in case the ground rises
        give('dig', top.x + way * step, top.y + step);
      }
      give('walk', top.x + way * stairs.steps, top.y + stairs.steps); // as it may be open there already
      stairs.next = tick + REST;
    }
  }
}

/** Whether they're by the last step, which they dig from the one before */
const atBottom = (at: Point, { top, way, steps }: Stairs): boolean =>
  Math.abs(at.x - top.x - way * steps) <= 1 && Math.abs(at.y - top.y - steps) <= 1;

/** Whether they're in a room, or so near one that the first steps of new stairs could go through its walls */
function byRoom (sim: Sim, { x, y }: Point): boolean {
  const near = AT_ONCE + 1;
  for (let down = -near; down <= near; down++) {
    for (let across = -near; across <= near; across++) {
      if (sim.roomAt(x + across, y + down) !== undefined) return true;
    }
  }
  return false;
}

/** The first row of ground in a column, past any tree */
export function ground (sim: Sim, x: number): number {
  const above = (['air', 'trunk', 'leaves', 'fruit', 'sapling', 'sprout', 'grain'] as const).map(tile => TILES.indexOf(tile));
  const chunkX = Math.floor(x / CHUNK);
  for (let chunkY = -4; ; chunkY++) { // higher than any hill
    const { front } = sim.look(chunkX, chunkY);
    for (let y = 0; y < CHUNK; y++) {
      const tile = front[y * CHUNK + x - chunkX * CHUNK];
      if (!above.includes(tile)) return chunkY * CHUNK + y;
    }
  }
}
