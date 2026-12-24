/** What color each tile is drawn in, in the world and in the panel. For development only, like the rest of core.html. */
import type { TILES } from './core.ts';

export const TILE_COLORS: Readonly<Record<typeof TILES[number], readonly [red: number, green: number, blue: number]>> = {
  air: [126, 166, 196],
  earth: [121, 85, 58],
  stone: [112, 110, 112],
  coal: [8, 8, 12],
  copper: [201, 120, 62],
  iron: [186, 160, 140],
  granite: [78, 74, 92],
  trunk: [92, 62, 36],
  bedrock: [20, 18, 22],
  ladder: [217, 165, 95]
};
