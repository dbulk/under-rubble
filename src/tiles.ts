export interface Tile {
  readonly name: string
  /** Can be stood on, and not walked through */
  readonly solid: boolean
  /** How long it takes to dig */
  readonly seconds: number
}

/** Every kind of tile. A world, and so a save, holds places in this list: add to the end, and never reorder. */
export const TILES: readonly Tile[] = [
  { name: 'air', solid: false, seconds: 0 },
  { name: 'earth', solid: true, seconds: 0.3 }
];

export const AIR = 0;
export const EARTH = 1;
