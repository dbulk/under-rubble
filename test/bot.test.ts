import assert from 'node:assert/strict';
import { test } from 'node:test';
import { STAGES, play } from './bot.ts';

// A few worlds the bot can get all the way through. 9 has lurkers to drive off on the way, and in 578 the bot is knocked out.
const SEEDS = [0, 9, 578];
const LONGEST = 5 * 60; // seconds of play, a few times what these take

const through = (seed: number, onlySeen: boolean): void => {
  const { at, stuck, broken } = play(seed, onlySeen);
  assert.equal(stuck, undefined, `seed ${seed}`);
  assert.deepEqual(broken, [], `seed ${seed}`);
  for (const stage of STAGES) {
    assert.ok((at[stage] ?? Infinity) < LONGEST, `${stage} at ${at[stage]} s in seed ${seed}`);
  }
};

test('a bot gets from bare hands to the bottom and back up', () => {
  for (const seed of SEEDS) {
    through(seed, false);
  }
});

test('and does it going only for what has been seen', () => {
  through(0, true);
});

test('a seed always plays out the same', () => {
  assert.deepEqual(play(9), play(9));
});
