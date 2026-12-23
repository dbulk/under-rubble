import { FALL, WADE, WALK } from './paths.ts';
import type { Point, World } from './world.ts';

/** Where someone has got to, with any move half made */
export interface Walk extends Point {
  readonly from: Point
  readonly fallen: number
  readonly seconds: number
  readonly elapsed: number
}

/** Someone in the world, who moves a tile at a time. Where to is up to whoever moves them. */
export class Walker {
  /** The tile they're in, or are moving into */
  x: number;
  y: number;
  /** The tile being moved out of, or the same one when still */
  from: Point;
  /** Tiles fallen since there was last something to stand on, or deep water */
  fallen = 0;
  private readonly world: World;
  private readonly pace: number;
  private move: { readonly seconds: number, elapsed: number } | undefined;

  /** The pace is how many times slower than the digger they walk */
  constructor (world: World, { x, y }: Point, pace = 1) {
    this.world = world;
    this.pace = pace;
    this.x = x;
    this.y = y;
    this.from = { x, y };
  }

  get moving (): boolean {
    return this.move !== undefined;
  }

  /** Where to draw them, between tiles while moving */
  get position (): Point {
    const { move, from, x, y } = this;
    const part = move === undefined ? 1 : move.elapsed / move.seconds;
    return { x: from.x + (x - from.x) * part, y: from.y + (y - from.y) * part };
  }

  /** Starts to fall, if there's nothing to stand on. Returns whether it did. */
  fall (): boolean {
    const { world, x, y } = this;
    const falls = !world.stands(x, y);
    if (falls) {
      this.fallen = world.water.deep(x, y + 1) ? 0 : this.fallen + 1;
      this.go({ x, y: y + 1 }, FALL);
    }
    return falls;
  }

  /** Ends a fall, and returns how far it was */
  land (): number {
    const { fallen } = this;
    this.fallen = 0;
    return fallen;
  }

  /** Starts on one of the moves there are from here */
  walk (to: Point): void {
    this.go(to, this.pace * (this.world.water.deep(to.x, to.y) ? WALK * WADE : WALK));
  }

  /** Carries on with a move. Returns whether that finished it. */
  advance (dt: number): boolean {
    const { move } = this;
    if (move === undefined) {
      return false;
    }
    move.elapsed += dt;
    if (move.elapsed < move.seconds) {
      return false;
    }
    this.stop();
    return true;
  }

  /** Puts them somewhere at once */
  put ({ x, y }: Point): void {
    this.x = x;
    this.y = y;
    this.stop();
  }

  save (): Walk {
    const { x, y, from, fallen, move } = this;
    return { x, y, from: { ...from }, fallen, seconds: move?.seconds ?? 0, elapsed: move?.elapsed ?? 0 };
  }

  load ({ x, y, from, fallen, seconds, elapsed }: Walk): void {
    this.put({ x, y });
    this.fallen = fallen;
    if (seconds > 0) {
      this.from = { ...from };
      this.move = { seconds, elapsed };
    }
  }

  private stop (): void {
    this.from = { x: this.x, y: this.y };
    this.move = undefined;
  }

  private go (to: Point, seconds: number): void {
    this.from = { x: this.x, y: this.y };
    this.x = to.x;
    this.y = to.y;
    this.move = { seconds, elapsed: 0 };
  }
}
