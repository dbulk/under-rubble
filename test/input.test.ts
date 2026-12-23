import assert from 'node:assert/strict';
import { test } from 'node:test';
import { Camera } from '../src/camera.ts';
import { Touches } from '../src/input.ts';

test('a small slip is still a tap, and a drag is not', () => {
  const touches = new Touches();
  touches.begin(1, 10, 10);
  assert.equal(touches.move(1, 13, 10), undefined);
  assert.equal(touches.end(1), true);
  touches.begin(1, 10, 10);
  assert.equal(touches.move(1, 40, 10)?.dx, 30);
  assert.equal(touches.end(1), false);
});

test('two fingers pinch, and neither taps', () => {
  const touches = new Touches();
  touches.begin(1, 0, 0);
  touches.begin(2, 100, 0);
  assert.deepEqual(touches.move(2, 200, 0), { x: 100, y: 0, dx: 50, dy: 0, scale: 2 });
  assert.equal(touches.end(1), false);
  assert.equal(touches.end(2), false);
});

test('zooming keeps what is under the pointer there', () => {
  const camera = new Camera({ width: 100, height: 100 });
  Object.assign(camera, { width: 400, height: 300 });
  camera.center(50, 50);
  const before = camera.toWorld(300, 40);
  camera.zoomAt(1.5, 300, 40);
  const after = camera.toWorld(300, 40);
  assert.ok(Math.hypot(before.x - after.x, before.y - after.y) < 1e-9);
  assert.equal(camera.zoom, 48);
});

test('it can not be dragged away from the world', () => {
  const camera = new Camera({ width: 100, height: 100 });
  camera.drag(1e6, -1e6);
  assert.deepEqual([camera.x, camera.y], [0, 100]);
});
