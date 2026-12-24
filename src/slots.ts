/** Draws what's in a bag or the chest as slots. For development only, like the rest of core.html. */
import type { Carried, Stack } from './core.ts';
import { TILE_COLORS } from './tile-colors.ts';

const SPACE = '\u00a0'; // so that an empty slot is as tall as the rest

/** How many things there are, of how many there could be if every slot were full */
export function bagTotal ({ slots, holds, stacks }: Carried): string {
  return `${total(stacks)} of ${slots * holds}`;
}

/** What there's still room for, as they go to the chest when they come to something there isn't */
export function bagRoom ({ slots, holds, stacks }: Carried): string {
  const empty = slots - stacks.length;
  if (empty > 0) return `${empty} empty ${empty === 1 ? 'slot' : 'slots'}`;
  const more = new Set(stacks.filter(({ count }) => count < holds).map(({ material }) => material));
  return more.size === 0 ? 'Full' : `Only room for more ${[...more].join(', ')}`;
}

/** Every slot, in use or not, filled up as far as it is */
export function bagSlots ({ slots, holds, stacks }: Carried): HTMLElement {
  return list(Array.from({ length: slots }, (_, i) => {
    if (i >= stacks.length) return slot(undefined, 0, SPACE);
    return slot(stacks[i], stacks[i].count / holds, `${stacks[i].count} of ${holds}`);
  }));
}

/** Shows what's in the main chest, wherever it is */
export class ChestPanel {
  private readonly root: HTMLElement;
  private shown = '';

  constructor (root: HTMLElement) {
    this.root = root;
  }

  show (stacks: readonly Stack[]): void {
    const now = JSON.stringify(stacks);
    if (now === this.shown) return; // so that it can be selected
    this.shown = now;
    this.root.replaceChildren(
      heading('Main chest', total(stacks).toLocaleString('en')),
      // It has room for any number, so there's no telling how full it is
      stacks.length === 0 ? text('p', 'Nothing yet') : list(stacks.map(stack => slot(stack, 1, stack.count.toLocaleString('en'))))
    );
  }
}

/** With something short at the other end of the line */
export function heading (name: string, about: string): HTMLElement {
  const made = text('h2', name);
  made.append(text('span', about));
  return made;
}

const total = (stacks: readonly Stack[]): number => stacks.reduce((sum, { count }) => sum + count, 0);

function list (slots: HTMLElement[]): HTMLElement {
  const made = document.createElement('ul');
  made.className = 'slots';
  made.append(...slots);
  return made;
}

/** `full` is from 0 to 1 */
function slot (stack: Stack | undefined, full: number, about: string): HTMLElement {
  const made = document.createElement('li');
  const box = document.createElement('div');
  if (stack) {
    const fill = document.createElement('div');
    fill.style.height = `${full * 100}%`;
    fill.style.background = `rgb(${TILE_COLORS[stack.material].join(' ')})`;
    box.append(fill);
  }
  made.append(box, text('span', stack?.material ?? 'empty'), text('span', about));
  return made;
}

function text (tag: string, content: string): HTMLElement {
  const made = document.createElement(tag);
  made.textContent = content;
  return made;
}
