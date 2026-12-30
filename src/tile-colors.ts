/** What color each tile is drawn in, in the world and in the panel. For development only, like the rest of core.html. */
import { TILES } from './core.ts';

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
  ladder: [217, 165, 95],
  bench: [226, 74, 58], // unlike anything around it, to stand out
  leaves: [74, 124, 58],
  sapling: [150, 204, 84],
  planks: [185, 138, 84],
  door: [136, 84, 44],
  bed: [176, 58, 66],
  torch: [255, 196, 72],
  hatch: [232, 196, 128], // paler than the planks around it
  fruit: [222, 60, 48],
  sprout: [120, 176, 72],
  grain: [236, 206, 84]
};

const BY_NUMBER = TILES.map(tile => TILE_COLORS[tile]);

/** What a tile looks like, by the numbers of its front and of the wall behind, which shows in a cave, and better where it's lit */
export function colorOf (front: number, back: number, lit = false): readonly [red: number, green: number, blue: number] {
  if (front !== 0 || back === 0) return BY_NUMBER[front];
  const [red, green, blue] = BY_NUMBER[back];
  return lit ? [red * 0.7, green * 0.62, blue * 0.5] : [red * 0.3, green * 0.3, blue * 0.3];
}
