import type { ItemName } from './items.ts';

export interface Tile {
  readonly name: string
  /** Can be stood on, and not walked through */
  readonly solid: boolean
  /** How long it takes to dig */
  readonly seconds: number
  /** How good a pickaxe it takes, where 0 is bare hands */
  readonly hardness: number
  /** Can be climbed, and stood in or on */
  readonly climbs?: boolean
  /** How bright it is, up to 15 */
  readonly glow?: number
  /** What digging it gives */
  readonly drops?: ItemName
  /** Comes down when what's under it is dug, as a tree does */
  readonly falls?: boolean
}

/** Every kind of tile. A world, and so a save, holds places in this list: add to the end, and never reorder. */
export const TILES: readonly Tile[] = [
  { name: 'air', solid: false, seconds: 0, hardness: 0 },
  { name: 'earth', solid: true, seconds: 0.3, hardness: 0, drops: 'earth' },
  { name: 'stone', solid: true, seconds: 0.9, hardness: 1, drops: 'stone' },
  { name: 'coal', solid: true, seconds: 0.9, hardness: 1, drops: 'coal' },
  { name: 'copper', solid: true, seconds: 1.2, hardness: 1, drops: 'copper' },
  { name: 'iron', solid: true, seconds: 1.8, hardness: 2, drops: 'iron' },
  { name: 'granite', solid: true, seconds: 3, hardness: 3, drops: 'granite' },
  { name: 'trunk', solid: false, seconds: 0.5, hardness: 0, drops: 'wood', falls: true },
  { name: 'planks', solid: true, seconds: 0.5, hardness: 0, drops: 'wood' },
  { name: 'ladder', solid: false, seconds: 0.15, hardness: 0, climbs: true, drops: 'ladder' },
  { name: 'torch', solid: false, seconds: 0.15, hardness: 0, glow: 13, drops: 'torch' },
  { name: 'unused', solid: false, seconds: 0, hardness: 0 } // once the relic. Older saves have it, so never give its number to anything else.
];

export const AIR = 0;
export const EARTH = 1;
export const STONE = 2;
export const COAL = 3;
export const COPPER = 4;
export const IRON = 5;
export const GRANITE = 6;
export const TRUNK = 7;
export const PLANKS = 8;
export const LADDER = 9;
export const TORCH = 10;
export const UNUSED = 11;
