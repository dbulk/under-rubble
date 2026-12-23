import { TILES } from './tiles.ts';
import type { World } from './world.ts';

const colors: Record<string, string> = { air: '#a9c9dd', earth: '#7a5236' };

/** What a tile looks like. The only place that knows, so that art can replace the colors. */
export function drawTile (context: CanvasRenderingContext2D, world: World, x: number, y: number, left: number, top: number, width: number, height: number): void {
  context.fillStyle = colors[TILES[world.get(x, y)].name];
  context.fillRect(left, top, width, height);
}
