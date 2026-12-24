import { el } from '@dbulk/game-shell';
import type { Game } from './game.ts';
import { ITEMS } from './items.ts';
import { RECIPES, type Recipe } from './recipes.ts';

/** The list of what can be made, with a button for each */
export function bench (game: Game, onMake: (recipe: Recipe) => void): HTMLElement {
  const rows = RECIPES.map((recipe) => {
    const { makes, count } = recipe;
    const name = `${ITEMS[makes].label}${count > 1 ? ` × ${count}` : ''}`;
    const needs = el('small');
    // Not disabled, which would lose the focus when the last one is made
    const button = el('button', { type: 'button', ariaLabel: `Make ${name}` }, 'Make');
    button.addEventListener('click', () => {
      if (game.canMake(recipe)) {
        onMake(recipe);
        show();
      }
    });
    return { recipe, needs, button, element: el('li', {}, el('span', {}, name, needs), button) };
  });
  const show = (): void => {
    for (const { recipe, needs, button, element } of rows) {
      element.hidden = game.outdone(recipe.makes);
      button.ariaDisabled = String(!game.canMake(recipe));
      needs.textContent = recipe.needs.map(([item, count]) => `${ITEMS[item].label} ${game.carried[item]}/${count}`).join(', ');
    }
  };
  show();
  return el('ul', { className: 'bench' }, ...rows.map(({ element }) => element));
}
