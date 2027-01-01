/** Draws what's in a bag or the chest as slots. For development only, like the rest of core.html. */
import { TICKS_PER_SECOND, type Carried, type Food, type Material, type Society, type Stack } from './core.ts';
import { TILE_COLORS } from './tile-colors.ts';

const SPACE = '\u00a0'; // so that an empty slot is as tall as the rest

/** How many things there are, of how many there could be if every slot were full. A pickaxe isn't counted, and nor is its slot. */
export function bagTotal ({ slots, holds, pickaxe, stacks }: Carried): string {
  return `${total(stacks)} of ${(slots - (pickaxe ? 1 : 0)) * holds}`;
}

/** What there's still room for, as they go to the chest when they come to something there isn't */
export function bagRoom ({ slots, holds, pickaxe, stacks }: Carried): string {
  const empty = slots - stacks.length - (pickaxe ? 1 : 0);
  if (empty > 0) return `${empty} empty ${empty === 1 ? 'slot' : 'slots'}`;
  const more = new Set(stacks.filter(({ count }) => count < holds).map(({ material }) => material));
  return more.size === 0 ? 'Full' : `Only room for more ${[...more].join(', ')}`;
}

/** Every slot, in use or not, filled up as far as it is. A pickaxe is first, and goes down as it wears out. */
export function bagSlots ({ slots, holds, pickaxe, stacks }: Carried): HTMLElement {
  const used = [
    ...pickaxe ? [slot(`${pickaxe.tool} pickaxe`, pickaxe.tool, pickaxe.uses / pickaxe.lasts, `${pickaxe.uses} of ${pickaxe.lasts}`)] : [],
    ...stacks.map(({ material, count }) => slot(material, material, count / holds, `${count} of ${holds}`))
  ];
  return list([...used, ...Array.from({ length: slots - used.length }, () => slot('empty', undefined, 0, SPACE))]);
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
      stacks.length === 0 ? text('p', 'Nothing yet') : list(stacks.map(({ material, count }) => slot(material, material, 1, count.toLocaleString('en'))))
    );
  }
}

const SOON = 5 * 60 * TICKS_PER_SECOND; // ticks until someone starves, before it's marked

/** Shows how long the food will do */
export class FoodPanel {
  private readonly root: HTMLElement;
  private shown = '';

  constructor (root: HTMLElement) {
    this.root = root;
  }

  show ({ people, dead, stored, carried, lying, lasts }: Food): void {
    const minutes = lasts === undefined ? 0 : Math.floor(lasts / 60 / TICKS_PER_SECOND);
    const lines = [
      `${stored} in the chest, ${carried} carried, ${lying} on the ground near it`,
      lasts === undefined ? 'Everyone has died'
        : `With no more, someone starves in ${minutes === 0 ? 'under a minute' : minutes === 1 ? '1 minute' : `${minutes} minutes`}`,
      `${people} alive${dead === 0 ? '' : `, ${dead} starved`}`
    ];
    const soon = lasts === undefined || lasts < SOON;
    const now = JSON.stringify([lines, soon]);
    if (now === this.shown) return; // so that it can be selected
    this.shown = now;
    const [where, when, who] = lines.map(line => text('p', line));
    when.classList.toggle('soon', soon);
    this.root.replaceChildren(heading('Food', (stored + carried + lying).toLocaleString('en')), when, where, who);
  }
}

/** Shows how many there are, and whether each has a bed */
export class SocietyPanel {
  private readonly root: HTMLElement;
  private shown = '';

  constructor (root: HTMLElement) {
    this.root = root;
  }

  show ({ people, beds, bedsComing }: Society): void {
    const line = `For ${people.toLocaleString('en')} ${people === 1 ? 'person' : 'people'}${bedsComing === 0 ? '' : `, and ${bedsComing} more being built`}`;
    const now = JSON.stringify([beds, line]);
    if (now === this.shown) return; // so that it can be selected
    this.shown = now;
    this.root.replaceChildren(heading('Beds', beds.toLocaleString('en')), text('p', line));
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

/** Filled with the color of a material, or empty without one. `full` is from 0 to 1. */
function slot (name: string, material: Material | undefined, full: number, about: string): HTMLElement {
  const made = document.createElement('li');
  const box = document.createElement('div');
  if (material) {
    const fill = document.createElement('div');
    fill.style.height = `${full * 100}%`;
    fill.style.background = `rgb(${TILE_COLORS[material].join(' ')})`;
    box.append(fill);
  }
  made.append(box, text('span', name), text('span', about));
  return made;
}

function text (tag: string, content: string): HTMLElement {
  const made = document.createElement(tag);
  made.textContent = content;
  return made;
}
