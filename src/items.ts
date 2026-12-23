import { EARTH, GRANITE, LADDER, PLANKS, STONE, TORCH } from './tiles.ts';

export type ItemName = 'earth' | 'stone' | 'granite' | 'wood' | 'coal' | 'copper' | 'iron' | 'ladder' | 'torch' | 'woodPick' | 'copperPick' | 'ironPick' | 'relic';

export interface Item {
  readonly label: string
  /** The tile it becomes when it's built with */
  readonly places?: number
  /** For a pickaxe: the hardest tile it digs, and how many times faster than bare hands. The best one carried is used. */
  readonly pick?: { readonly power: number, readonly speed: number }
}

/** Everything that can be carried, in the order it's shown. Saves use the names, so never change one. */
export const ITEMS: Readonly<Record<ItemName, Item>> = {
  earth: { label: 'Earth', places: EARTH },
  stone: { label: 'Stone', places: STONE },
  granite: { label: 'Granite', places: GRANITE },
  wood: { label: 'Wood', places: PLANKS },
  ladder: { label: 'Ladder', places: LADDER },
  torch: { label: 'Torch', places: TORCH },
  coal: { label: 'Coal' },
  copper: { label: 'Copper' },
  iron: { label: 'Iron' },
  woodPick: { label: 'Wooden pickaxe', pick: { power: 1, speed: 1.5 } },
  copperPick: { label: 'Copper pickaxe', pick: { power: 2, speed: 2.2 } },
  ironPick: { label: 'Iron pickaxe', pick: { power: 3, speed: 3.5 } },
  relic: { label: 'Relic' }
};

export const ITEM_NAMES = Object.keys(ITEMS) as ItemName[];

export type Carried = Record<ItemName, number>;

export const nothing = (): Carried => Object.fromEntries(ITEM_NAMES.map((name) => [name, 0])) as Carried;
