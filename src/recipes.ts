import type { ItemName } from './items.ts';

export interface Recipe {
  readonly makes: ItemName
  readonly count: number
  readonly needs: ReadonlyArray<readonly [item: ItemName, count: number]>
}

export const RECIPES: readonly Recipe[] = [
  { makes: 'ladder', count: 3, needs: [['wood', 1]] },
  { makes: 'torch', count: 4, needs: [['wood', 1], ['coal', 1]] },
  { makes: 'woodPick', count: 1, needs: [['wood', 4]] },
  { makes: 'copperPick', count: 1, needs: [['wood', 2], ['copper', 5]] },
  { makes: 'ironPick', count: 1, needs: [['wood', 2], ['iron', 5]] }
];
