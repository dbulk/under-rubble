import type { ItemName } from './items.ts';
import { AIR, TILES } from './tiles.ts';
import type { World } from './world.ts';

const SKY = '#a9c9dd';
const CAVE = '#33251c';
const STONE = '#7b7c84';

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

const plain = (color: string) => (context: CanvasRenderingContext2D, [left, top, width, height]: Box): void => {
  context.fillStyle = color;
  context.fillRect(left, top, width, height);
};

/** Part of a tile, in fractions of it */
const part = (context: CanvasRenderingContext2D, [left, top, width, height]: Box, x: number, y: number, across: number, down: number): void => {
  context.fillRect(left + x * width, top + y * height, across * width, down * height);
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

/** What a tile looks like. The only place that knows, so that art can replace the colors. */
export function drawTile (context: CanvasRenderingContext2D, world: World, x: number, y: number, box: Box): void {
  const tile = world.get(x, y);
  if (!TILES[tile].solid) { // something may be behind it
    plain(world.underground(x, y) ? CAVE : SKY)(context, box);
  }
  if (tile !== AIR) {
    looks[TILES[tile].name](context, box);
  }
}
