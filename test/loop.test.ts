import assert from 'node:assert/strict';
import { beforeEach, mock, test } from 'node:test';
import { Loop, MAX_FRAME, STEP } from '../src/loop.ts';

// A screen that refreshes when told to
let waiting = new Map<number, FrameRequestCallback>();
let requests = 0;
mock.method(performance, 'now', () => 0);
Object.assign(globalThis, {
  requestAnimationFrame: (callback: FrameRequestCallback): number => {
    waiting.set(++requests, callback);
    return requests;
  },
  cancelAnimationFrame: (request: number): void => { waiting.delete(request); }
});
const refresh = (seconds: number): void => {
  const callbacks = [...waiting.values()];
  waiting.clear();
  callbacks.forEach((callback) => { callback(seconds * 1000); });
};

beforeEach(() => { waiting = new Map(); });

test('steps are the same length at any refresh rate, and time left over is kept', () => {
  let steps = 0;
  let frames = 0;
  const loop = new Loop((dt) => { assert.equal(dt, STEP); steps++; }, () => { frames++; });
  loop.start();
  refresh(STEP * 1.75);
  assert.equal(steps, 1);
  refresh(STEP * 3.5);
  assert.equal(steps, 3);
  assert.equal(frames, 2);
});

test('a long hiccup is mostly skipped', () => {
  let steps = 0;
  let drawn = 0;
  const loop = new Loop(() => { steps++; }, (elapsed) => { drawn = elapsed; });
  loop.start();
  refresh(60);
  assert.equal(drawn, MAX_FRAME);
  assert.ok(steps <= MAX_FRAME / STEP);
});

test('a step can stop it, and that frame is still drawn', () => {
  let steps = 0;
  let frames = 0;
  const loop: Loop = new Loop(() => { steps++; loop.stop(); }, () => { frames++; });
  loop.start();
  refresh(STEP * 5);
  refresh(STEP * 10);
  assert.equal(steps, 1);
  assert.equal(frames, 1);
  assert.equal(loop.running, false);
});

test('stopping and starting between frames leaves one loop running', () => {
  let frames = 0;
  const loop = new Loop(() => {}, () => { frames++; });
  loop.start();
  loop.stop();
  loop.start();
  refresh(STEP);
  assert.equal(frames, 1);
});
