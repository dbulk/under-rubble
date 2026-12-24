import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { inflateSync } from 'node:zlib';
import { loadCore } from '../../src/core.ts';
import { draw, takeSnapshot, toPng } from '../picture.ts';

const core = await loadCore(readFileSync(new URL('../build/wasm/core.wasm', import.meta.url)));

test('pictures of a world are all in one frame, and show what was dug', () => {
  const sim = core.start(1n);
  const { x, y } = sim.person(1)!.at;
  const before = takeSnapshot(sim);
  assert.equal(sim.order({ tick: 1, person: 1, kind: 'dig', x: x + 40, y: y + 5 }), true); // in the next chunk
  sim.tick(1500);
  const pictures = draw(core, 1n, [before, takeSnapshot(sim)]);
  sim.free();

  const count = ({ colors }: { colors: Uint8Array }, color: readonly number[]) => {
    let found = 0;
    for (let i = 0; i < colors.length; i += 3) if (color.every((part, j) => colors[i + j] === part)) found++;
    return found;
  };
  const [first, last] = pictures;
  assert.deepEqual([first.wide, first.tall], [last.wide, last.tall]);
  assert.ok(first.wide >= 128); // two chunks, at two pixels a tile
  const dug = [236, 222, 184];
  assert.equal(count(first, dug), 0);
  assert.ok(count(last, dug) > 0);
  for (const picture of pictures) assert.equal(count(picture, [40, 255, 120]), 4); // the chest

  const png = toPng(last);
  assert.equal(png.toString('latin1', 1, 4), 'PNG');
  assert.deepEqual([png.readUInt32BE(16), png.readUInt32BE(20)], [last.wide, last.tall]);
  const length = png.readUInt32BE(33);
  assert.equal(inflateSync(png.subarray(41, 41 + length)).length, (last.wide * 3 + 1) * last.tall);
});
