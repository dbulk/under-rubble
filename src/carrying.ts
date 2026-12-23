import { ITEMS, ITEM_NAMES, type Carried, type ItemName } from './items.ts';
import type { Recipe } from './recipes.ts';
import { TILES } from './tiles.ts';
import type { World } from './world.ts';

// What can be dug and made with what's carried

const HANDS = { power: 0, speed: 1 };

/** What the best pickaxe carried can do */
export function bestPick (carried: Carried): { readonly power: number, readonly speed: number } {
  return ITEM_NAMES.reduce((best, item) => {
    const { pick } = ITEMS[item];
    return carried[item] > 0 && pick !== undefined && pick.power > best.power ? pick : best;
  }, HANDS);
}

/** The pickaxe it would take to dig here, or undefined if what's carried will do */
export function missing (carried: Carried, world: World, x: number, y: number): ItemName | undefined {
  const hardness = world.has(x, y) ? TILES[world.get(x, y)].hardness : 0;
  return hardness <= bestPick(carried).power ? undefined : ITEM_NAMES.find((item) => (ITEMS[item].pick?.power ?? 0) >= hardness);
}

/** Whether it's a pickaxe no better than the one carried */
export function outdone (carried: Carried, item: ItemName): boolean {
  const { pick } = ITEMS[item];
  return pick !== undefined && pick.power <= bestPick(carried).power;
}

export function canMake (carried: Carried, { makes, needs }: Recipe): boolean {
  return !outdone(carried, makes) && needs.every(([item, count]) => carried[item] >= count);
}

/** Swaps what a recipe needs, which has to be there, for what it makes */
export function make (carried: Carried, { makes, count, needs }: Recipe): void {
  needs.forEach(([item, needed]) => { carried[item] -= needed; });
  carried[makes] += count;
}
