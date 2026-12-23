import assert from 'node:assert/strict';
import { test } from 'node:test';
import { COUNT, Game } from '../src/game.ts';
import { seeded } from '../src/random.ts';

test('a seed always gives the same board, with every number on it', () => {
  const { numbers } = new Game(seeded(1));
  assert.deepEqual(new Game(seeded(1)).numbers, numbers);
  assert.notDeepEqual(new Game(seeded(2)).numbers, numbers);
  assert.deepEqual([...numbers].sort(), [1, 2, 3, 4, 5, 6, 7, 8, 9]);
});

test('numbers only count in order', () => {
  const game = new Game(seeded(1));
  assert.equal(game.tap(2), 'wrong');
  assert.equal(game.tap(1), 'right');
  assert.equal(game.tap(1), null);
  assert.equal(game.next, 2);
});

test('the last number wins and stops the clock', () => {
  const game = new Game(seeded(1));
  game.step(1.5);
  for (let number = 1; number < COUNT; number++) {
    assert.equal(game.tap(number), 'right');
  }
  assert.equal(game.tap(COUNT), 'won');
  game.step(1);
  assert.equal(game.time, 1.5);
});

test('only a won game scores, and a faster one scores more', () => {
  const play = (seconds: number): Game => {
    const game = new Game(seeded(1));
    game.step(seconds);
    assert.equal(game.score, 0);
    for (let number = 1; number <= COUNT; number++) {
      game.tap(number);
    }
    return game;
  };
  assert.equal(play(4).score, 2000);
  assert.ok(play(3).score > play(4).score);
});
