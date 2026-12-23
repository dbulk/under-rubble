import type { CreatureName } from './creatures.ts';
import { DAWN, DAY, DUSK, NIGHTFALL } from './day.ts';
import type { ItemName } from './items.ts';
import { BASE, BOTTOM, LEFT, PATTERN_NAMES, RIGHT, TEXELS, TOP, VARIANTS, grassy, openSides, pattern, variant, type PatternName } from './textures.ts';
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
const WATER = '#3a86c8';
const SURFACE = '#b4e4f7';

export const itemColors: Readonly<Record<ItemName, string>> = {
  earth: BASE.earth,
  stone: BASE.stone,
  granite: BASE.granite,
  wood: BASE.planks,
  coal: BASE.coal,
  copper: BASE.copper,
  iron: BASE.iron,
  ladder: '#d9a55f',
  torch: '#ffb13b',
  woodPick: '#b98a54',
  copperPick: '#e07b39',
  ironPick: '#f0d2bd',
  relic: '#5ff0d0'
};

type Box = readonly [left: number, top: number, width: number, height: number];

const FINE = 12; // pixels a tile from which textures show, below which there are too many to draw them all
const SIDES = 8; // and from which the sides get edges too, not just the top and bottom
const STEPS = 64; // of darkness, for flat colors

/** Part of the way from one color to another */
const mix = (from: string, to: string, part: number): string => {
  const [a, b] = [from, to].map((color) => Number.parseInt(color.slice(1), 16));
  const channel = (shift: number): number => Math.round(((a >> shift) & 255) * (1 - part) + ((b >> shift) & 255) * part) << shift;
  return `#${(channel(16) | channel(8) | channel(0)).toString(16).padStart(6, '0')}`;
};

let dim = 0; // how dark to paint, in steps, which leaves what's behind alone
const dimmed = new Map<string, string[]>(); // each color at each step, as it's asked for

const paint = (context: CanvasRenderingContext2D, color: string): void => {
  if (dim === 0) {
    context.fillStyle = color;
    return;
  }
  let steps = dimmed.get(color);
  if (steps === undefined) {
    dimmed.set(color, steps = []);
  }
  context.fillStyle = steps[dim] ??= mix(color, DARK, dim / STEPS);
};

/** Part of a tile, in fractions of it */
const part = (context: CanvasRenderingContext2D, [left, top, width, height]: Box, x: number, y: number, across: number, down: number): void => {
  context.fillRect(left + x * width, top + y * height, across * width, down * height);
};

let sheet: HTMLCanvasElement | null | undefined; // every version of every pattern, made once

/** A row for each pattern and a column for each version, or null where there's no drawing */
function patterns (): HTMLCanvasElement | null {
  if (sheet === undefined) {
    const canvas = document.createElement('canvas');
    canvas.width = VARIANTS * TEXELS;
    canvas.height = PATTERN_NAMES.length * TEXELS;
    const context = canvas.getContext('2d');
    sheet = context === null ? null : canvas;
    PATTERN_NAMES.forEach((name, row) => {
      for (let version = 0; context !== null && version < VARIANTS; version++) {
        pattern(name, version, (color, x, y, across = 1, down = 1) => {
          context.fillStyle = color;
          // Kept to its own square
          context.fillRect(version * TEXELS + x, row * TEXELS + y, Math.min(across, TEXELS - x), Math.min(down, TEXELS - y));
        });
      }
    });
  }
  return sheet;
}

const stamp = (context: CanvasRenderingContext2D, from: HTMLCanvasElement, name: PatternName, version: number, box: Box): void => {
  context.drawImage(from, version * TEXELS, PATTERN_NAMES.indexOf(name) * TEXELS, TEXELS, TEXELS, ...box);
};

/** A solid tile, both as its texture and as the flat colors used when it's too small for that to show */
interface Material {
  readonly texture: PatternName
  readonly colors: readonly string[] // flat, and a little different from tile to tile
  readonly light: string // for its top edge
  readonly shadow: string // and the others
  /** What tells it apart when small */
  readonly bits?: (context: CanvasRenderingContext2D, box: Box) => void
}

const material = (texture: PatternName, color: string, bits?: Material['bits']): Material => ({
  texture,
  colors: [color, mix(color, '#000000', 0.06), mix(color, '#ffffff', 0.05)],
  light: mix(color, '#ffffff', 0.3),
  shadow: mix(color, '#000000', 0.4),
  bits
});

const ore = (name: 'coal' | 'copper' | 'iron', places: ReadonlyArray<Box>): Material => material(name, BASE.stone, (context, box) => {
  paint(context, BASE[name]);
  for (const place of places) {
    part(context, box, ...place);
  }
});

const materials: Readonly<Record<string, Material>> = {
  earth: material('earth', BASE.earth),
  stone: material('stone', BASE.stone),
  coal: ore('coal', [[0.2, 0.2, 0.6, 0.6]]), // one lump
  copper: ore('copper', [[0.05, 0.6, 0.35, 0.35], [0.33, 0.33, 0.35, 0.35], [0.6, 0.05, 0.35, 0.35]]), // slantwise
  iron: ore('iron', [[0.1, 0.15, 0.8, 0.22], [0.1, 0.62, 0.8, 0.22]]), // bands
  granite: material('granite', BASE.granite),
  planks: material('planks', BASE.planks),
  relic: material('granite', BASE.granite)
};

/** What isn't solid */
const looks: Readonly<Record<string, (context: CanvasRenderingContext2D, box: Box, version: number, fine: boolean) => void>> = {
  trunk: (context, box, version, fine) => {
    paint(context, '#6b4a2b');
    part(context, box, 0.3, 0, 0.4, 1);
    if (fine) { // bark
      paint(context, '#4f351e');
      part(context, box, 0.37, version / 16, 0.07, 0.4);
      part(context, box, 0.55, 0.55 - version / 16, 0.07, 0.45);
      paint(context, '#85603a');
      part(context, box, 0.47, (version % 4) / 6, 0.06, 0.3);
    }
  },
  ladder: (context, box) => {
    paint(context, itemColors.ladder);
    part(context, box, 0.12, 0, 0.12, 1);
    part(context, box, 0.76, 0, 0.12, 1);
    part(context, box, 0.12, 0.2, 0.76, 0.12);
    part(context, box, 0.12, 0.7, 0.76, 0.12);
  },
  torch: (context, box) => {
    paint(context, itemColors.wood);
    part(context, box, 0.44, 0.45, 0.12, 0.45);
    paint(context, itemColors.torch);
    part(context, box, 0.36, 0.15, 0.28, 0.32);
  }
};

/** A solid tile, with edges where it faces something open, and grass on earth under the sky */
function drawSolid (context: CanvasRenderingContext2D, world: World, x: number, y: number, box: Box, name: string, dark: number, zoom: number): void {
  const look = materials[name];
  const version = variant(x, y);
  const sides = openSides(world, x, y);
  const grass = name === 'earth' && (sides & TOP) !== 0 && grassy(world, x, y);
  const [, , width, height] = box;
  const from = zoom >= FINE ? patterns() : null;
  if (from === null) {
    dim = Math.round(dark * STEPS);
    paint(context, look.colors[version % look.colors.length]);
    context.fillRect(...box);
    look.bits?.(context, box);
    const shown = zoom >= SIDES ? sides : sides & (TOP | BOTTOM);
    if (shown !== 0) {
      const [across, down] = [Math.max(1, Math.round(width / 8)) / width, Math.max(1, Math.round(height / 8)) / height];
      if (shown & (RIGHT | BOTTOM | LEFT)) {
        paint(context, look.shadow);
        if (shown & RIGHT) part(context, box, 1 - across, 0, across, 1);
        if (shown & BOTTOM) part(context, box, 0, 1 - down, 1, down);
        if (shown & LEFT) part(context, box, 0, 0, across, 1);
      }
      if (shown & TOP) {
        paint(context, grass ? BASE.grass : look.light);
        part(context, box, 0, 0, 1, grass ? 2 * down : down);
      }
    }
    dim = 0;
  } else {
    context.imageSmoothingEnabled = false; // sharp squares
    stamp(context, from, look.texture, version, box);
    if (sides & RIGHT) stamp(context, from, 'right', version, box);
    if (sides & BOTTOM) stamp(context, from, 'bottom', version, box);
    if (sides & LEFT) stamp(context, from, 'left', version, box);
    if (sides & TOP) stamp(context, from, grass ? 'grass' : 'top', version, box);
  }
  if (name === 'relic') {
    context.fillStyle = itemColors.relic;
    part(context, box, 0.25, 0.25, 0.5, 0.5);
  }
  // Flat colors are dark already, but not what's on them
  if (dark > 0 && (from !== null || name === 'relic')) {
    context.globalAlpha = dark;
    context.fillStyle = DARK;
    context.fillRect(...box);
    context.globalAlpha = 1;
  }
}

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
  const hex = (color: number): string => `#${color.toString(16).padStart(6, '0')}`;
  return mix(hex(before), hex(after), (time - from) / (to - from));
}

/** Standing water has a bright line on top, and falling water is narrower the less there is */
function drawWater (context: CanvasRenderingContext2D, world: World, x: number, y: number, box: Box): void {
  const { water } = world;
  const under = y > 0 && water.get(x, y - 1) > 0;
  const amount = under && water.deep(x, y) ? 1 : water.get(x, y) / FULL; // no gaps in a pool while it moves
  paint(context, WATER);
  if (!world.solid(x, y + 1) && !water.deep(x, y + 1)) {
    const width = 0.2 + 0.8 * amount;
    part(context, box, (1 - width) / 2, 0, width, 1);
    return;
  }
  part(context, box, 0, 1 - amount, 1, amount);
  if (!under) {
    paint(context, SURFACE);
    part(context, box, 0, 1 - amount, 1, Math.min(amount, 0.12));
  }
}

/**
 * What a tile looks like, from 0 for fully lit to 1 for black. The only place that knows, so that art can replace the colors.
 * The zoom is what decides the detail, so it's the same all over the view.
 * The sky isn't darkened, as its color already goes by the time, but what stands in front of it is.
 */
export function drawTile (context: CanvasRenderingContext2D, world: World, x: number, y: number, box: Box, sky: string, dark: number, zoom: number): void {
  const fine = zoom >= FINE;
  const tile = world.get(x, y);
  const { solid, name } = TILES[tile];
  const open = !solid && !world.underground(x, y);
  if (dark >= 1 && !open) {
    context.fillStyle = DARK;
    context.fillRect(...box);
    return;
  }
  if (solid) {
    drawSolid(context, world, x, y, box, name, dark, zoom);
    return;
  }
  // Something may be behind it
  dim = open ? 0 : Math.round(dark * STEPS);
  paint(context, open ? sky : CAVE);
  context.fillRect(...box);
  dim = Math.round(dark * STEPS);
  if (world.water.get(x, y) > 0) {
    drawWater(context, world, x, y, box);
  }
  if (tile !== AIR) {
    looks[name](context, box, variant(x, y), fine);
  }
  dim = 0;
}
