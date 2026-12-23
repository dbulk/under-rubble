import assert from 'node:assert/strict';
import { test } from 'node:test';
import { STAGES, play } from './bot.ts';

// A few worlds the game can be finished in. 10 has lurkers to drive off on the way, and in 563 the bot is knocked out.
const SEEDS = [0, 10, 563];
const LONGEST = 5 * 60; // seconds of play, a few times what these take

const won = (seed: number, onlySeen: boolean): void => {
  const { at, stuck, broken } = play(seed, onlySeen);
  assert.equal(stuck, undefined, `seed ${seed}`);
  assert.deepEqual(broken, [], `seed ${seed}`);
  for (const stage of STAGES) {
    assert.ok((at[stage] ?? Infinity) < LONGEST, `${stage} at ${at[stage]} s in seed ${seed}`);
  }
};

test('a bot gets from bare hands to the relic and back up', () => {
  for (const seed of SEEDS) {
    won(seed, false);
  }
});

test('and does it going only for what has been seen', () => {
  won(0, true);
});

test('a seed always plays out the same', () => {
  assert.deepEqual(play(10), play(10));
});
