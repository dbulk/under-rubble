import assert from 'node:assert/strict';
import { test } from 'node:test';
import { isRunning, look, press, settle, wait } from './browser.ts';
import type { Game } from '../src/game.ts';

await import('../src/main.ts'); // once there's a browser for it

type Rubble = HTMLElement & { game: Game, state: string };

test('it plays without storage, takes keys, and stops while paused', async () => {
  const element = document.createElement('under-rubble') as Rubble;
  document.body.replaceChildren(element);
  await settle();
  look(element).click('Play');
  assert.equal(element.state, 'playing');
  press('ArrowDown');
  wait(1);
  assert.equal(element.game.carried.earth, 1);
  press('2');
  assert.equal(element.game.holding, undefined);
  press('2', 'Digit2');
  assert.equal(element.game.holding, 'earth');
  press('Escape');
  assert.equal(isRunning(), false);
  assert.equal(look(element).title, 'Paused');
});

test('tools are made from the Make button, and play goes on after', async () => {
  const element = document.createElement('under-rubble') as Rubble;
  document.body.replaceChildren(element);
  await settle();
  look(element).click('Play');
  element.game.carried.wood = 5;
  press('e', 'KeyE');
  assert.equal(look(element).title, 'Make');
  const makes = [...element.shadowRoot?.querySelectorAll<HTMLButtonElement>('.bench button') ?? []];
  makes[2].click();
  makes[2].click();
  makes[0].click();
  makes[0].click();
  assert.deepEqual([element.game.carried.woodPick, element.game.carried.ladder, element.game.carried.wood], [1, 3, 0]);
  wait(1);
  look(element).click('Done');
  assert.equal(element.state, 'playing');
});

test('bringing the relic up says so, and play goes on after', async () => {
  const element = document.createElement('under-rubble') as Rubble;
  document.body.replaceChildren(element);
  await settle();
  look(element).click('Play');
  element.game.carried.relic = 1;
  element.game.y = 0; // it lands on the surface
  wait(5);
  assert.equal(look(element).title, 'You Did It');
  look(element).click('Keep Digging');
  assert.equal(element.state, 'playing');
});

test('health shows only while some is missing', async () => {
  const element = document.createElement('under-rubble') as Rubble;
  document.body.replaceChildren(element);
  await settle();
  look(element).click('Play');
  const health = element.shadowRoot?.querySelector<HTMLElement>('.health');
  wait(0.1);
  assert.equal(health?.hidden, true);
  element.game.hurt(3);
  wait(0.1);
  assert.deepEqual([health.hidden, health.textContent], [false, 'Health 7 of 10']);
  wait(20);
  assert.equal(health.hidden, true);
});
