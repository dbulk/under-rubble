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
  assert.equal(element.game.earth, 1);
  press('Escape');
  assert.equal(isRunning(), false);
  assert.equal(look(element).title, 'Paused');
});
