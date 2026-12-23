import assert from 'node:assert/strict';
import { test } from 'node:test';
import { isRunning, look, press, wait } from './browser.ts';
import { COUNT, type Game } from '../src/game.ts';

await import('../src/main.ts'); // once there's a browser for it

type Template = HTMLElement & { game: Game, state: string };

function play (): Template {
  const element = document.createElement('template-game') as Template;
  document.body.replaceChildren(element);
  wait(1);
  look(element).click('Play');
  return element;
}

test('the clock runs only while it is played', () => {
  const element = play();
  wait(1);
  const { time } = element.game;
  assert.ok(Math.abs(time - 1) < 0.1);
  press('Escape');
  assert.equal(isRunning(), false);
  wait(5);
  press('Escape');
  assert.equal(element.game.time, time);
});

test('the last number ends the game, and the next one starts afresh', () => {
  const element = play();
  const { game } = element;
  wait(1);
  for (let number = 1; number <= COUNT; number++) {
    assert.equal(element.state, 'playing');
    look(element).click(String(number));
  }
  assert.equal(element.state, 'over');
  assert.match(look(element).title, /You scored/);
  wait(1);
  look(element).click('Play Again');
  assert.notEqual(element.game, game);
  assert.equal(element.game.next, 1);
});
