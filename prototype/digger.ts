// What the digger looks like, in squares on the same 16 by 16 grid as the textures, so that sprites can replace it
import { itemColors } from './looks.ts';
import type { Pose } from './pose.ts';
import { TEXELS } from './textures.ts';
import type { Point } from './world.ts';

type Box = readonly [left: number, top: number, width: number, height: number];
/** A rectangle of squares, facing right */
type Part = readonly [color: string, x: number, y: number, across: number, down: number];

const FINE = 12; // pixels a tile from which there's more than a simple shape
const LINE = '#120d0b'; // around it all, to stand out on what's light
const HELMET = '#ffc933';
const LAMP = '#fffbe0';
const SKIN = '#f2b98f';
const EYE = '#2b1a12';
const SHIRT = '#e23b2e';
const SLEEVE = '#a92a22';
const LEG = '#8d9fd8';
const FAR_LEG = '#5b6aa6';
const BOOT = '#d9cdb8';
const WOOD = '#c8925a';

/** Ways to hold out an arm, around from straight up by way of straight ahead */
const WAYS: readonly Point[] = [[0, -1], [1, -1], [1, 0], [1, 1], [0, 1], [-1, 1], [-1, 0], [-1, -1]].map(([x, y]) => ({ x, y }));

const head: readonly Part[] = [
  [SKIN, 6, 5, 5, 3],
  [EYE, 9, 5, 1, 2],
  [HELMET, 6, 1, 4, 1],
  [HELMET, 5, 2, 6, 2],
  [HELMET, 4, 4, 9, 1],
  [LAMP, 11, 2, 1, 2]
];
const torso: Part = [SHIRT, 5, 8, 6, 4];

/** A leg from the hip to where the foot is, which may be off the ground */
const leg = (color: string, hip: number, foot: number, lift = 0): Part[] => [
  [color, hip, 12, 3, 2 - lift],
  [color, foot, 14 - lift, 2, 1],
  [BOOT, foot, 15 - lift, 3, 1]
];
const apart = (back = FAR_LEG, front = LEG): Part[] => [...leg(back, 5, 4), ...leg(front, 8, 10)];
const together = (lifted?: 'back' | 'front'): Part[] =>
  [...leg(FAR_LEG, 6, 6, lifted === 'back' ? 1 : 0), ...leg(LEG, 8, 8, lifted === 'front' ? 1 : 0)];

/** A square around a place */
const dot = (color: string, { x, y }: Point, size: number): Part => [color, x - size / 2, y - size / 2, size, size];

/** The place this far from one, a way that's a length of one */
const along = (from: Point, way: Point, far: number, aside = 0): Point =>
  ({ x: from.x + way.x * far - way.y * aside, y: from.y + way.y * far + way.x * aside });

/** A pickaxe from the end of its handle to its head, which curves back to two points */
function pickaxe (color: string, from: Point, to: Point): Part[] {
  const length = Math.hypot(to.x - from.x, to.y - from.y);
  const way = { x: (to.x - from.x) / length, y: (to.y - from.y) / length };
  const thick = 1.3;
  const handle = Array.from({ length: Math.ceil(length * 2) }, (_, i) => dot(WOOD, along(from, way, i / 2), thick));
  const head = Array.from({ length: 15 }, (_, i) => (i - 7) / 2).map((aside) => dot(color, along(to, way, -((aside / 3.5) ** 2) * 2, aside), thick));
  return [...handle, ...head];
}

/** The pickaxe held upright in front, or just the arm */
const carrying = (color: string | undefined): Part[] => color === undefined
  ? [[SLEEVE, 7, 8, 3, 3], [SKIN, 7, 11, 3, 2]]
  : [...pickaxe(color, { x: 13.5, y: 14.5 }, { x: 13.5, y: 8 }), [SLEEVE, 7, 8, 3, 2], [SLEEVE, 9, 9, 3, 2], [SKIN, 12, 10, 3, 2]];

/** An arm held out one of the ways, with a pickaxe if there's a color for it */
function arm (way: number, color?: string, reach = 4): Part[] {
  const { x, y } = WAYS[way % WAYS.length];
  const d = { x: x / Math.hypot(x, y), y: y / Math.hypot(x, y) };
  const shoulder = { x: x === 0 ? 12 : 8, y: 9 }; // clear of the face when straight up or down
  const far = color === undefined ? reach : 3;
  const sleeve = Array.from({ length: far }, (_, i) => dot(SLEEVE, along(shoulder, d, i), 2));
  const hand = dot(SKIN, along(shoulder, d, far), 2.4);
  return color === undefined ? [...sleeve, hand] : [...sleeve, ...pickaxe(color, along(shoulder, d, far), along(shoulder, d, 9)), hand];
}

/** Everything there is of them, from the back to the front */
function parts ({ doing, facing, aim, frame, pick }: Pose): Part[] {
  const color = pick === undefined ? undefined : itemColors[pick];
  const whole = (legs: Part[], arms: Part[]): Part[] => [...legs, torso, ...head, ...arms];
  const way = Math.max(0, WAYS.findIndex(({ x, y }) => x === aim.x * facing && y === aim.y));
  switch (doing) {
    case 'stand':
      return whole([...leg(FAR_LEG, 5, 5), ...leg(LEG, 8, 9)], carrying(color));
    case 'walk': {
      const legs = [apart(), together('back'), apart(LEG, FAR_LEG), together('front')][frame];
      const up = frame % 2; // a bob as the legs pass
      return [...legs, ...[torso, ...head, ...carrying(color)].map(([paint, x, y, across, down]): Part => [paint, x, y - up, across, down])];
    }
    case 'climb': { // hand over hand
      const [high, low] = [3, 7];
      const [back, front] = frame === 0 ? [low, high] : [high, low];
      return whole(
        [...leg(FAR_LEG, 6, 5, frame === 0 ? 0 : 2), ...leg(LEG, 8, 9, frame === 0 ? 2 : 0)],
        [[SLEEVE, 3, 8, 3, 2], [SLEEVE, 2, back + 2, 2, 8 - back], [SKIN, 2, back, 2, 2],
          [SLEEVE, 9, 8, 5, 2], [SLEEVE, 13, front + 2, 2, 8 - front], [SKIN, 13, front, 2, 2]]);
    }
    case 'fall': // arms up
      return whole(
        [...leg(FAR_LEG, 5, 3, 1), ...leg(LEG, 8, 11, 1)],
        [[SLEEVE, 2, 8, 4, 2], [SLEEVE, 1, 5, 2, 4], [SKIN, 1, 3, 2, 2],
          [SLEEVE, 10, 8, 5, 2], [SLEEVE, 13, 5, 2, 4], [SKIN, 13, 3, 2, 2]]);
    case 'dig':
      return whole(apart(), arm(way + WAYS.length - 2 + frame, color));
    case 'build':
      return whole(apart(), arm(way, undefined, 4 + 2 * frame));
    case 'drive': // the other arm up too
      return whole(apart(), [[SLEEVE, 2, 8, 4, 2], [SLEEVE, 2, 4, 2, 4], [SKIN, 2, 2, 2, 2], ...arm(way + WAYS.length - 2 + 2 * frame, color)]);
  }
}

/** The digger in the tile with this box, which they reach a little out of */
export function drawDigger (context: CanvasRenderingContext2D, pose: Pose, [left, top, width, height]: Box, zoom: number): void {
  const fill = (color: string, x: number, y: number, across: number, down: number): void => {
    const from = pose.facing > 0 ? x : TEXELS - x - across;
    const [l, t] = [Math.round(left + from * width / TEXELS), Math.round(top + y * height / TEXELS)];
    context.fillStyle = color;
    context.fillRect(l, t, Math.round(left + (from + across) * width / TEXELS) - l, Math.round(top + (y + down) * height / TEXELS) - t);
  };
  if (zoom < FINE) {
    fill(SHIRT, 3, 6, 10, 10);
    fill(HELMET, 3, 1, 10, 5);
    return;
  }
  const all = parts(pose);
  for (const [, x, y, across, down] of all) {
    fill(LINE, x - 1, y - 1, across + 2, down + 2);
  }
  for (const part of all) {
    fill(...part);
  }
}
