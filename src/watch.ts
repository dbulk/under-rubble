import type { Pile, Point, Sim, Thing } from './core.ts';

/** A rectangle of chunks */
export interface Area {
  readonly left: number
  readonly top: number
  readonly wide: number
  readonly tall: number
}

/** A copy of one chunk's tiles, row by row, the things with their bottom left in it, and what lies loose there */
export interface Piece extends Point {
  readonly front: Uint8Array<ArrayBuffer>
  readonly back: Uint8Array<ArrayBuffer>
  readonly things: readonly Thing[]
  readonly piles: readonly Pile[]
}

export const keyOf = (x: number, y: number): string => `${x},${y}`;

export const holds = ({ left, top, wide, tall }: Area, { x, y }: Point): boolean =>
  x >= left && x < left + wide && y >= top && y < top + tall;

/** The chunks that someone is looking at, and which of them they have yet to be sent. It never changes the simulation. */
export class Watch {
  private readonly sim: Sim;
  private area: Area = { left: 0, top: 0, wide: 0, tall: 0 };
  private places: Point[] = []; // its chunks, from the middle out
  private readonly sent = new Map<string, number>(); // how many times each had been changed by then

  constructor (sim: Sim) {
    this.sim = sim;
  }

  /** What's left behind counts as thrown away, so it's sent again on coming back to it */
  move (area: Area): void {
    this.area = area;
    const places: Point[] = [];
    for (let y = area.top; y < area.top + area.tall; y++) {
      for (let x = area.left; x < area.left + area.wide; x++) places.push({ x, y });
    }
    const middle = { x: area.left + (area.wide - 1) / 2, y: area.top + (area.tall - 1) / 2 };
    const far = ({ x, y }: Point) => (x - middle.x) ** 2 + (y - middle.y) ** 2;
    this.places = places.sort((a, b) => far(a) - far(b));
    const kept = new Set(places.map(({ x, y }) => keyOf(x, y)));
    for (const key of this.sent.keys()) {
      if (!kept.has(key)) this.sent.delete(key);
    }
  }

  /** Everyone there now, and the main chest, for readCrowd */
  crowd (): Int32Array<ArrayBuffer> {
    const { left, top, wide, tall } = this.area;
    return this.sim.crowd(left, top, wide, tall);
  }

  /** Those that are new or have changed. Stop partway and the rest come next time. */
  * news (): Generator<Piece, void, void> {
    for (const { x, y } of this.places) {
      const key = keyOf(x, y);
      const changes = this.sim.changes(x, y);
      if (this.sent.get(key) === changes) continue;
      const { front, back } = this.sim.look(x, y);
      this.sent.set(key, changes);
      yield { x, y, front: new Uint8Array(front), back: new Uint8Array(back), things: this.sim.things(x, y), piles: this.sim.piles(x, y) };
    }
  }
}
