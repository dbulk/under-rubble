/** Draws doors, beds, torches and what lies loose. For development only, like the rest of core.html. */
import { THINGS, type Pile, type Point, type Thing } from './core.ts';
import { TILE_COLORS } from './tile-colors.ts';

/** From a thing's top left, in tiles, with a color */
type Part = readonly [x: number, y: number, wide: number, tall: number, color: string];

const css = (what: Thing['what']): string => `rgb(${TILE_COLORS[what].join(' ')})`;
const [WOOD, DARK, CLOTH, METAL] = ['#6b4526', '#4a2f1a', '#efe6d2', '#e8c35a'];

const CLOSED: readonly Part[] = [[0.1, 0, 0.8, 2, DARK], [0.18, 0.08, 0.64, 1.92, css('door')], [0.28, 0.2, 0.44, 0.65, WOOD], [0.28, 1.1, 0.44, 0.7, WOOD], [0.64, 0.92, 0.12, 0.12, METAL]];
/** Seen from its edge, so that whoever is in it can be too */
const OPEN: readonly Part[] = [[0, 0, 0.22, 2, DARK], [0.05, 0.08, 0.12, 1.92, css('door')]];
const BED: readonly Part[] = [[0, 0.1, 0.12, 0.9, DARK], [1.88, 0.4, 0.12, 0.6, DARK], [0.12, 0.7, 1.76, 0.15, WOOD], [0.12, 0.45, 1.76, 0.25, css('bed')], [0.12, 0.35, 0.5, 0.25, CLOTH]];
const TORCH: readonly Part[] = [[0.43, 0.45, 0.14, 0.55, WOOD], [0.35, 0.15, 0.3, 0.35, css('torch')], [0.43, 0.27, 0.14, 0.2, '#fff4c4']];

export const covers = ({ what, x, y }: Thing, at: Point): boolean =>
  at.x >= x && at.x < x + THINGS[what].wide && at.y <= y && at.y > y - THINGS[what].tall;

/** Someone in a doorway, or on their way in or out, has the door open */
export const isOpen = (door: Thing, people: readonly { readonly at: Point, readonly to: Point }[]): boolean =>
  people.some(({ at, to }) => covers(door, at) || covers(door, to));

/** `across` and `down` give where a place in the world is on the canvas, in whole pixels */
export function drawThing (context: CanvasRenderingContext2D, across: (x: number) => number, down: (y: number) => number, thing: Thing, open: boolean): void {
  const { what, x } = thing;
  const top = thing.y + 1 - THINGS[what].tall;
  if (what === 'torch') {
    const [middle, flame, far] = [across(x + 0.5), down(top + 0.35), across(x + 4) - across(x)];
    const glow = context.createRadialGradient(middle, flame, 0, middle, flame, far);
    glow.addColorStop(0, 'rgb(255 196 72 / 0.35)');
    glow.addColorStop(1, 'rgb(255 196 72 / 0)');
    context.fillStyle = glow;
    context.fillRect(middle - far, flame - far, far * 2, far * 2);
  }
  const parts = what === 'door' ? open ? OPEN : CLOSED : what === 'bed' ? BED : TORCH;
  for (const [left, high, wide, tall, color] of parts) {
    const [startX, startY] = [across(x + left), down(top + high)];
    context.fillStyle = color;
    context.fillRect(startX, startY, across(x + left + wide) - startX, down(top + high + tall) - startY);
  }
}

const [A_ROW, ROWS] = [2, 2]; // in a pile, and any more than fill it aren't drawn

/** Where each of a pile is drawn, from the bottom up, by its top left and how wide it is, in tiles */
export function piled (count: number): (readonly [x: number, y: number, wide: number])[] {
  const wide = 0.4;
  return Array.from({ length: Math.min(count, A_ROW * ROWS) }, (_, i) =>
    [0.05 + i % A_ROW * 0.5, 0.55 - Math.floor(i / A_ROW) * 0.5, wide]);
}

export function drawPile (context: CanvasRenderingContext2D, across: (x: number) => number, down: (y: number) => number, { what, x, y, count }: Pile): void {
  context.fillStyle = `rgb(${TILE_COLORS[what].join(' ')})`;
  for (const [left, top, wide] of piled(count)) {
    const [startX, startY] = [across(x + left), down(y + top)];
    context.fillRect(startX, startY, across(x + left + wide) - startX, down(y + top + wide) - startY);
  }
}
