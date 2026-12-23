import { el } from './dom.ts';
import type { Game } from './game.ts';
import { ITEMS, ITEM_NAMES, type ItemName } from './items.ts';
import { itemColors } from './looks.ts';

interface Slot {
  readonly item: ItemName | undefined // or bare hands
  readonly element: HTMLElement
  readonly count: HTMLElement
}

/** What's carried, and what taps build with. Only what can be built with is a button. */
export class Bar {
  readonly element = el('div', { className: 'bar', role: 'group', ariaLabel: 'What to build with' });
  private readonly slots: readonly Slot[];
  private readonly onChoose: (item: ItemName | undefined) => void;

  constructor (onChoose: (item: ItemName | undefined) => void) {
    this.onChoose = onChoose;
    this.slots = [this.slot(undefined), ...ITEM_NAMES.map((item) => this.slot(item))];
    this.element.append(...this.slots.map(({ element }) => element));
  }

  /** Called every frame, so it touches only what changed */
  show ({ carried, holding }: Game): void {
    for (const { item, element, count } of this.slots) {
      const text = item === undefined ? '' : String(carried[item]);
      if (count.textContent !== text) {
        count.textContent = text;
      }
      const hidden = item !== undefined && item !== holding && carried[item] === 0;
      if (element.hidden !== hidden) {
        element.hidden = hidden;
      }
      const pressed = String(item === holding);
      if (element instanceof HTMLButtonElement && element.ariaPressed !== pressed) {
        element.ariaPressed = pressed;
      }
    }
  }

  /** Chooses by place among the buttons that show, from 0 */
  choose (place: number): void {
    const slot = this.slots.filter(({ element }) => element instanceof HTMLButtonElement && !element.hidden)[place] as Slot | undefined;
    if (slot !== undefined) {
      this.onChoose(slot.item);
    }
  }

  private slot (item: ItemName | undefined): Slot {
    const count = el('b');
    if (item === undefined) {
      const element = el('button', { type: 'button' }, 'Hands');
      element.addEventListener('click', () => { this.onChoose(undefined); });
      return { item, element, count };
    }
    const swatch = el('i');
    swatch.style.background = itemColors[item];
    const { label, places } = ITEMS[item];
    if (places === undefined) {
      return { item, element: el('span', {}, swatch, `${label} `, count), count };
    }
    const element = el('button', { type: 'button' }, swatch, `${label} `, count);
    element.addEventListener('click', () => { this.onChoose(item); });
    return { item, element, count };
  }
}
