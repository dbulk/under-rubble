import assert from 'node:assert/strict';
import { test } from 'node:test';
import { REFUSALS } from '../src/core.ts';
import { drawPreview, whyNot } from '../src/preview.ts';

const home = { person: 7, kind: 'home', x: 10, y: 20, material: 'planks', size: { wide: 5, tall: 3 } } as const;

test('every reason to refuse an order has words of its own', () => {
  const said = REFUSALS.flatMap(why => why === 'none' ? [] : [whyNot(why, home)]);
  assert.equal(new Set(said).size, REFUSALS.length - 1);
  assert.ok(said.every(text => /\.$/.test(text)));
  assert.match(whyNot('person', home), /miner 7/);
});

/** The rectangles outlined, in tiles */
function outlined (...given: [Parameters<typeof drawPreview>[2], Parameters<typeof drawPreview>[3]]) {
  const boxes: number[][] = [];
  const context = { save () {}, restore () {}, beginPath () {}, rect () {}, fill () {}, fillRect () {}, strokeRect (...box: number[]) { boxes.push(box); } };
  drawPreview(context as unknown as CanvasRenderingContext2D, { across: x => x, down: y => y, scale: 1 }, ...given);
  return boxes;
}

test('a home shows its walls and door, which keeps to its side when the answer is for a tile away', () => {
  const door = { x: 15, y: 22 }; // on the right
  assert.deepEqual(outlined(home, { order: home, refused: undefined, door }), [[9, 19, 7, 5], [15, 21, 1, 2]]);
  assert.deepEqual(outlined({ ...home, x: 11 }, { order: home, refused: undefined, door }), [[10, 19, 7, 5], [16, 21, 1, 2]]);
  assert.deepEqual(outlined({ ...home, size: { wide: 9, tall: 3 } }, { order: home, refused: undefined, door }), [[9, 19, 11, 5]]); // until it's known
});

test('what is to be cleared has no walls', () => {
  assert.deepEqual(outlined({ person: 1, kind: 'clear', x: 1, y: 2, size: { wide: 4, tall: 6 } }, undefined), [[1, 2, 4, 6]]);
});
