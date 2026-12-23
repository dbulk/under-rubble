import type { CreatureName } from './creatures.ts';
import { DAWN, DAY, DUSK, NIGHTFALL } from './day.ts';
import type { ItemName } from './items.ts';
import { AIR, TILES } from './tiles.ts';
import { FULL } from './water.ts';
import type { World } from './world.ts';

/** The color of the sky at times of day, in seconds from the morning, changing evenly from each to the next */
const SKIES: ReadonlyArray<readonly [time: number, color: number]> = [
  [0, 0xc3d6d6], // morning
  [90, 0xa9c9dd],
  [150, 0x97c4e8], // noon
  [DUSK - 60, 0xa9c9dd],
  [DUSK, 0xd9b48c],
  [DUSK + 25, 0xc9785f], // dusk
  [NIGHTFALL, 0x1d2947],
  [(NIGHTFALL + DAWN) / 2, 0x141d38], // midnight
  [DAWN, 0x1d2947],
  [DAWN + 35, 0xb9788a], // dawn
  [DAY, 0xc3d6d6]
];
const DARK = '#0b0908';
const CAVE = '#33251c';
const STONE = '#7b7c84';
const WATER = '#3a86c8';
const SURFACE = '#b4e4f7';

export const itemColors: Readonly<Record<ItemName, string>> = {
  earth: '#7a5236',
  stone: STONE,
  granite: '#57475f',
  wood: '#b98a54',
  coal: '#1f1f24',
  copper: '#e07b39',
  iron: '#f0d2bd',
  ladder: '#d9a55f',
  torch: '#ffb13b',
  woodPick: '#b98a54',
  copperPick: '#e07b39',
  ironPick: '#f0d2bd',
  relic: '#5ff0d0'
};

type Box = readonly [left: number, top: number, width: number, height: number];

let shade = 0; // how dark to make each part as it's drawn, to leave what's behind it alone

const fill = (context: CanvasRenderingContext2D, left: number, top: number, width: number, height: number): void => {
  context.fillRect(left, top, width, height);
  if (shade > 0) {
    const color = context.fillStyle;
    context.globalAlpha = shade;
    context.fillStyle = DARK;
    context.fillRect(left, top, width, height);
    context.globalAlpha = 1;
    context.fillStyle = color;
  }
};

const plain = (color: string) => (context: CanvasRenderingContext2D, [left, top, width, height]: Box): void => {
  context.fillStyle = color;
  fill(context, left, top, width, height);
};

/** Part of a tile, in fractions of it */
const part = (context: CanvasRenderingContext2D, [left, top, width, height]: Box, x: number, y: number, across: number, down: number): void => {
  fill(context, left + x * width, top + y * height, across * width, down * height);
};

const ore = (color: string) => (context: CanvasRenderingContext2D, box: Box): void => {
  plain(STONE)(context, box);
  context.fillStyle = color;
  part(context, box, 0.15, 0.2, 0.3, 0.25);
  part(context, box, 0.55, 0.45, 0.3, 0.3);
  part(context, box, 0.2, 0.7, 0.2, 0.15);
};

const looks: Readonly<Record<string, (context: CanvasRenderingContext2D, box: Box) => void>> = {
  earth: plain(itemColors.earth),
  stone: plain(STONE),
  coal: ore(itemColors.coal),
  copper: ore(itemColors.copper),
  iron: ore(itemColors.iron),
  granite: plain(itemColors.granite),
  planks: plain(itemColors.wood),
  trunk: (context, box) => {
    context.fillStyle = '#6b4a2b';
    part(context, box, 0.3, 0, 0.4, 1);
  },
  ladder: (context, box) => {
    context.fillStyle = itemColors.ladder;
    part(context, box, 0.12, 0, 0.12, 1);
    part(context, box, 0.76, 0, 0.12, 1);
    part(context, box, 0.12, 0.2, 0.76, 0.12);
    part(context, box, 0.12, 0.7, 0.76, 0.12);
  },
  torch: (context, box) => {
    context.fillStyle = itemColors.wood;
    part(context, box, 0.44, 0.45, 0.12, 0.45);
    context.fillStyle = itemColors.torch;
    part(context, box, 0.36, 0.15, 0.28, 0.32);
  },
  relic: (context, box) => {
    plain(itemColors.granite)(context, box);
    context.fillStyle = itemColors.relic;
    part(context, box, 0.25, 0.25, 0.5, 0.5);
  }
};

const creatures: Readonly<Record<CreatureName, { readonly body: string, readonly eyes: string }>> = {
  lurker: { body: '#6d5a8c', eyes: '#f4ff7a' }
};

/** A creature over the tiles, with its body as dark as where it is, and eyes that show in the dark by as much as is asked */
export function drawCreature (context: CanvasRenderingContext2D, kind: CreatureName, box: Box, dark: number, eyes: number): void {
  const look = creatures[kind];
  context.globalAlpha = Math.max(0, 1 - dark);
  context.fillStyle = look.body;
  part(context, box, 0.1, 0.4, 0.8, 0.45);
  part(context, box, 0.25, 0.25, 0.5, 0.15);
  for (const leg of [0.12, 0.42, 0.72]) {
    part(context, box, leg, 0.85, 0.16, 0.15);
  }
  context.globalAlpha = Math.max(eyes, 1 - dark);
  context.fillStyle = look.eyes;
  part(context, box, 0.24, 0.45, 0.18, 0.2);
  part(context, box, 0.58, 0.45, 0.18, 0.2);
  context.globalAlpha = 1;
}

export function skyColor (clock: number): string {
  const time = clock % DAY;
  const next = SKIES.findIndex(([at]) => at > time);
  const [[from, before], [to, after]] = [SKIES[next - 1], SKIES[next]];
  const part = (time - from) / (to - from);
  const mix = (shift: number): number => Math.round(((before >> shift) & 255) * (1 - part) + ((after >> shift) & 255) * part) << shift;
  return `#${(mix(16) | mix(8) | mix(0)).toString(16).padStart(6, '0')}`;
}

/** Standing water has a bright line on top, and falling water is narrower the less there is */
function drawWater (context: CanvasRenderingContext2D, world: World, x: number, y: number, box: Box): void {
  const { water } = world;
  const under = y > 0 && water.get(x, y - 1) > 0;
  const amount = under && water.deep(x, y) ? 1 : water.get(x, y) / FULL; // no gaps in a pool while it moves
  context.fillStyle = WATER;
  if (!world.solid(x, y + 1) && !water.deep(x, y + 1)) {
    const width = 0.2 + 0.8 * amount;
    part(context, box, (1 - width) / 2, 0, width, 1);
    return;
  }
  part(context, box, 0, 1 - amount, 1, amount);
  if (!under) {
    context.fillStyle = SURFACE;
    part(context, box, 0, 1 - amount, 1, Math.min(amount, 0.12));
  }
}

/**
 * What a tile looks like, from 0 for fully lit to 1 for black. The only place that knows, so that art can replace the colors.
 * The sky isn't darkened, as its color already goes by the time, but what stands in front of it is.
 */
export function drawTile (context: CanvasRenderingContext2D, world: World, x: number, y: number, box: Box, sky: string, dark: number): void {
  const tile = world.get(x, y);
  const { solid, name } = TILES[tile];
  const open = !solid && !world.underground(x, y);
  if (dark >= 1 && !open) {
    context.fillStyle = DARK;
    context.fillRect(...box);
    return;
  }
  if (!solid) { // something may be behind it
    plain(open ? sky : CAVE)(context, box);
  }
  shade = open ? dark : 0;
  if (world.water.get(x, y) > 0) {
    drawWater(context, world, x, y, box);
  }
  if (tile !== AIR) {
    looks[name](context, box);
  }
  shade = 0;
  if (!open && dark > 0) {
    context.globalAlpha = dark;
    context.fillStyle = DARK;
    context.fillRect(...box);
    context.globalAlpha = 1;
  }
}
