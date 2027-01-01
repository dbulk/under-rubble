import './browser.ts';
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { bagRoom, bagSlots, bagTotal, ChestPanel, FoodPanel, SocietyPanel } from '../src/slots.ts';

const stacks = [{ material: 'earth', count: 10 }, { material: 'coal', count: 4 }, { material: 'earth', count: 7 }] as const;
const words = (root: Element) => [...root.querySelectorAll('li')].map(slot => [...slot.querySelectorAll('span')].map(({ textContent }) => textContent.trim()).join(' ').trim());
const heights = (root: Element) => [...root.querySelectorAll('li')].map(slot => slot.querySelector<HTMLElement>('div > div')?.style.height);

test('a bag is every slot it has, each as full as it is', () => {
  const bag = { slots: 4, holds: 10, pickaxe: undefined, stacks };
  assert.deepEqual(words(bagSlots(bag)), ['earth 10 of 10', 'coal 4 of 10', 'earth 7 of 10', 'empty']);
  assert.deepEqual(heights(bagSlots(bag)), ['100%', '40%', '70%', undefined]);
  assert.equal(bagTotal(bag), '21 of 40');
});

test('a pickaxe takes up a slot, and shows how much is left of it', () => {
  const bag = { slots: 5, holds: 10, pickaxe: { tool: 'stone', uses: 30, lasts: 40 }, stacks } as const;
  assert.deepEqual(words(bagSlots(bag)), ['stone pickaxe 30 of 40', 'earth 10 of 10', 'coal 4 of 10', 'earth 7 of 10', 'empty']);
  assert.equal(heights(bagSlots(bag))[0], '75%');
  assert.equal(bagTotal(bag), '21 of 40');
  assert.equal(bagRoom(bag), '1 empty slot');
  assert.equal(bagRoom({ ...bag, slots: 4 }), 'Only room for more coal, earth');
});

test('it says what there is still room for', () => {
  assert.equal(bagRoom({ slots: 8, holds: 10, pickaxe: undefined, stacks }), '5 empty slots');
  assert.equal(bagRoom({ slots: 4, holds: 10, pickaxe: undefined, stacks }), '1 empty slot');
  assert.equal(bagRoom({ slots: 3, holds: 10, pickaxe: undefined, stacks }), 'Only room for more coal, earth');
  assert.equal(bagRoom({ slots: 1, holds: 10, pickaxe: undefined, stacks: [stacks[0]] }), 'Full');
});

test('the chest is listed by material, and not made again while it stays the same', () => {
  const root = document.createElement('div');
  const panel = new ChestPanel(root);
  panel.show([]);
  assert.equal(root.textContent, 'Main chest0Nothing yet');
  panel.show([{ material: 'earth', count: 1234 }, { material: 'iron', count: 2 }]);
  assert.equal(root.querySelector('h2 span')!.textContent, '1,236');
  assert.deepEqual(words(root), ['earth 1,234', 'iron 2']);
  const first = root.firstChild;
  panel.show([{ material: 'earth', count: 1234 }, { material: 'iron', count: 2 }]);
  assert.equal(root.firstChild, first);
});

test('it says how many there are, and how many beds for them', () => {
  const root = document.createElement('div');
  const panel = new SocietyPanel(root);
  panel.show({ people: 10, beds: 1, bedsComing: 0 });
  assert.equal(root.textContent, 'Beds1For 10 people');
  panel.show({ people: 10, beds: 4, bedsComing: 3 });
  assert.equal(root.textContent, 'Beds4For 10 people, and 3 more being built');
});

test('it says how long the food will do, and marks it when that is not long', () => {
  const root = document.createElement('div');
  const panel = new FoodPanel(root);
  const food = { people: 3, dead: 0, stored: 5, carried: 12, lying: 4, lasts: 12.5 * 1200 };
  panel.show(food);
  assert.equal(root.querySelector('h2 span')!.textContent, '21');
  assert.deepEqual([...root.querySelectorAll('p')].map(({ textContent }) => textContent), ['With no more, someone starves in 12 minutes', '5 in the chest, 12 carried, 4 on the ground near it', '3 alive']);
  assert.equal(root.querySelector('.soon'), null);
  panel.show({ ...food, dead: 2, lasts: 100 });
  assert.equal(root.querySelector('.soon')!.textContent, 'With no more, someone starves in under a minute');
  assert.match(root.textContent!, /3 alive, 2 starved$/);
  panel.show({ ...food, people: 0, dead: 5, lasts: undefined });
  assert.equal(root.querySelector('.soon')!.textContent, 'Everyone has died');
});
