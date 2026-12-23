import { EARTH, GRANITE, PLANKS, STONE } from './tiles.ts';

export type ItemName = 'earth' | 'stone' | 'granite' | 'wood' | 'coal' | 'copper' | 'iron';

export interface Item {
  readonly label: string
  /** The tile it becomes when it's built with */
  readonly places?: number
}

/** Everything that can be carried, in the order it's shown. Saves use the names, so never change one. */
export const ITEMS: Readonly<Record<ItemName, Item>> = {
  earth: { label: 'Earth', places: EARTH },
  stone: { label: 'Stone', places: STONE },
  granite: { label: 'Granite', places: GRANITE },
  wood: { label: 'Wood', places: PLANKS },
  coal: { label: 'Coal' },
  copper: { label: 'Copper' },
  iron: { label: 'Iron' }
};

export const ITEM_NAMES = Object.keys(ITEMS) as ItemName[];

export type Carried = Record<ItemName, number>;

export const nothing = (): Carried => Object.fromEntries(ITEM_NAMES.map((name) => [name, 0])) as Carried;
