import { AIR, TILES } from './tiles.ts';
import type { World } from './world.ts';

const SKY = '#a9c9dd';
const CAVE = '#33251c';
const colors: Record<string, string> = { earth: '#7a5236' };

/** What a tile looks like. The only place that knows, so that art can replace the colors. */
export function drawTile (context: CanvasRenderingContext2D, world: World, x: number, y: number, left: number, top: number, width: number, height: number): void {
  const tile = world.get(x, y);
  context.fillStyle = tile !== AIR ? colors[TILES[tile].name] : world.underground(x, y) ? CAVE : SKY;
  context.fillRect(left, top, width, height);
}
