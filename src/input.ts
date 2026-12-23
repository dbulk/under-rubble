import type { Point } from './world.ts';

const SLACK = 8; // pixels a finger can slip and still tap

/** How far fingers dragged, and pinched around a middle */
export interface Drag extends Point {
  readonly dx: number
  readonly dy: number
  readonly scale: number
}

/** Tells taps, drags and pinches apart */
export class Touches {
  private readonly points = new Map<number, Point>();
  private start: Point = { x: 0, y: 0 };
  private tapping = false;

  begin (id: number, x: number, y: number): void {
    this.tapping = this.points.size === 0;
    this.start = { x, y };
    this.points.set(id, { x, y });
  }

  move (id: number, x: number, y: number): Drag | undefined {
    if (!this.points.has(id)) {
      return undefined;
    }
    if (this.tapping && Math.hypot(x - this.start.x, y - this.start.y) < SLACK) {
      return undefined;
    }
    this.tapping = false;
    const before = this.spread();
    this.points.set(id, { x, y });
    const after = this.spread();
    return {
      x: after.x,
      y: after.y,
      dx: after.x - before.x,
      dy: after.y - before.y,
      scale: before.size > 0 && after.size > 0 ? after.size / before.size : 1
    };
  }

  /** Returns whether it was a tap */
  end (id: number): boolean {
    return this.points.delete(id) && this.tapping;
  }

  cancel (): void {
    this.points.clear();
    this.tapping = false;
  }

  /** The middle of the first two fingers, and how far apart they are */
  private spread (): Point & { size: number } {
    const [a, b = a] = this.points.values();
    return { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, size: Math.hypot(a.x - b.x, a.y - b.y) };
  }
}

const directions: Record<string, readonly [dx: number, dy: number]> = {
  ArrowLeft: [-1, 0], KeyA: [-1, 0],
  ArrowRight: [1, 0], KeyD: [1, 0],
  ArrowUp: [0, -1], KeyW: [0, -1],
  ArrowDown: [0, 1], KeyS: [0, 1]
};

export const keyDirection = (code: string): readonly [dx: number, dy: number] | undefined => directions[code];
