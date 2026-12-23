import { FALL, WALK, moves } from './paths.ts';
import type { Footing, Point, World } from './world.ts';

const NONE = -1;

/** A tile to dig, and where to stand to do it */
export interface Dig extends Point {
  readonly from: Point
}

/** The world as it will be after some digging */
class Dug implements Footing {
  private readonly world: World;
  private readonly gone: readonly number[];

  constructor (world: World, gone: readonly number[]) {
    this.world = world;
    this.gone = gone;
  }

  solid (x: number, y: number): boolean {
    return this.world.solid(x, y) && !this.gone.includes(y * this.world.width + x);
  }

  climbs (x: number, y: number): boolean {
    return this.world.climbs(x, y);
  }

  stands (x: number, y: number): boolean {
    return this.solid(x, y + 1) || this.climbs(x, y) || this.climbs(x, y + 1);
  }
}

/** Numbers to take out cheapest first */
class Queue {
  private readonly heap: [cost: number, value: number][] = [];

  add (cost: number, value: number): void {
    const { heap } = this;
    let at = heap.length;
    while (at > 0) {
      const parent = (at - 1) >> 1;
      if (heap[parent][0] <= cost) {
        break;
      }
      heap[at] = heap[parent];
      at = parent;
    }
    heap[at] = [cost, value];
  }

  take (): [cost: number, value: number] | undefined {
    const { heap } = this;
    const first = heap[0] as [number, number] | undefined;
    const last = heap.pop();
    if (heap.length > 0 && last !== undefined) {
      let at = 0;
      for (let child = 1; child < heap.length; child = at * 2 + 1) {
        if (child + 1 < heap.length && heap[child + 1][0] < heap[child][0]) {
          child++;
        }
        if (heap[child][0] >= last[0]) {
          break;
        }
        heap[at] = heap[child];
        at = child;
      }
      heap[at] = last;
    }
    return first;
  }
}

/**
 * The quickest way to dig to each target, as what to dig in order, ending with the target. Undefined where there's none.
 * The seconds a tile takes are Infinity for one that can't be dug on the way.
 */
export function tunnels (world: World, start: Point, targets: readonly Point[], seconds: (x: number, y: number) => number): (Dig[] | undefined)[] {
  const { width } = world;
  const size = world.tiles.length;
  const at = (x: number, y: number): number => y * width + x;
  const point = (place: number): Point => ({ x: place % width, y: Math.floor(place / width) });
  const costs = new Float64Array(size).fill(Infinity);
  const from = new Int32Array(size).fill(NONE);
  const digs: (readonly Point[] | undefined)[] = Array.from({ length: size }); // what's dug to get into each tile
  const digger = new Int32Array(size).fill(NONE); // the last tile on the way to each that took digging to get into
  const done = new Uint8Array(size);
  const ends = targets.map(() => ({ cost: Infinity, place: NONE, corner: undefined as Point | undefined }));
  const queue = new Queue();
  costs[at(start.x, start.y)] = 0;
  queue.add(0, at(start.x, start.y));

  /** What has been dug near a tile on the way to it, which changes where it can go next */
  const dugNear = (place: number): number[] => {
    const { x, y } = point(place);
    const near: number[] = [];
    for (let step = digger[place]; step !== NONE; step = digger[from[step]]) {
      if (Math.abs(step % width - x) > 2) {
        continue; // what was dug to get into it is no more than a tile away from it
      }
      for (const dug of digs[step] ?? []) {
        if (Math.abs(dug.x - x) <= 1 && Math.abs(dug.y - y) <= 1) {
          near.push(at(dug.x, dug.y));
        }
      }
    }
    return near;
  };

  for (let next = queue.take(); next !== undefined; next = queue.take()) {
    const [cost, place] = next;
    if (ends.every((end) => end.cost <= cost)) {
      break;
    }
    if (done[place] === 1) {
      continue;
    }
    done[place] = 1;
    const { x, y } = point(place);
    const near = dugNear(place);
    const view = near.length > 0 ? new Dug(world, near) : world;
    const go = (to: Point, time: number, ...dig: Point[]): void => {
      const total = dig.reduce((sum, tile) => sum + seconds(tile.x, tile.y), cost + time);
      const into = at(to.x, to.y);
      if (total < costs[into]) {
        costs[into] = total;
        from[into] = place;
        digs[into] = dig;
        digger[into] = dig.length > 0 ? into : digger[place];
        queue.add(total, into);
      }
    };
    const stands = view.stands(x, y);
    for (const to of moves(view, x, y)) {
      go(to, stands ? WALK : FALL);
    }
    if (!stands) {
      continue;
    }

    targets.forEach((target, i) => {
      if (Math.abs(target.x - x) > 1 || Math.abs(target.y - y) > 1) {
        return;
      }
      const closed = target.x !== x && target.y !== y && view.solid(x, target.y) && view.solid(target.x, y);
      // Around a closed corner, one side of it goes first, but not the floor
      const corners = closed ? [{ x: target.x, y }, ...target.y < y ? [{ x, y: target.y }] : []] : [undefined];
      for (const corner of corners) {
        const total = cost + (corner === undefined ? 0 : seconds(corner.x, corner.y));
        if (total < ends[i].cost) {
          ends[i] = { cost: total, place, corner };
        }
      }
    });

    const above = { x, y: y - 1 };
    const below = { x, y: y + 1 };
    if (view.solid(x, y + 1)) {
      go(below, view.climbs(x, y) ? WALK : FALL, below);
    }
    if (view.climbs(x, y) && view.solid(x, y - 1)) {
      go(above, WALK, above);
    }
    for (const side of [x - 1, x + 1]) {
      if (view.solid(side, y)) {
        const along = { x: side, y };
        go(along, WALK, along);
        const step = { x: side, y: y - 1 }; // over it, with room overhead
        go(step, WALK, ...[above, step].filter((tile) => view.solid(tile.x, tile.y)));
      }
    }
  }

  return targets.map((target, i) => {
    const { place, corner } = ends[i];
    if (place === NONE) {
      return undefined;
    }
    const route: Dig[] = [];
    for (let step = digger[place]; step !== NONE; step = digger[from[step]]) {
      route.unshift(...(digs[step] ?? []).map((tile) => ({ ...tile, from: point(from[step]) })));
    }
    const last = point(place);
    return [...route, ...corner === undefined ? [] : [{ ...corner, from: last }], { x: target.x, y: target.y, from: last }];
  });
}
