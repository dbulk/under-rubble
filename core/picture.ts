/** Pictures of the whole world so far, for the lab, which has no canvas to draw on */
import { crc32, deflateSync } from 'node:zlib';
import { CHUNK, type Core, type Point, type Sim } from '../src/core.ts';
import { colorOf } from '../src/tile-colors.ts';

const DUG = [236, 222, 184] as const; // to stand out from the caves that were there
const BUILT = [170, 90, 200] as const;
const PERSON = [255, 40, 40] as const;
const CHEST = [40, 255, 120] as const;
const SCALE = 2; // pixels along each side of a tile

/** How it was at some tick: the chunks that had been changed by then, and where everyone was */
export interface Snapshot {
  readonly chunks: ReadonlyMap<string, Uint8Array>
  readonly people: readonly Point[]
}

export interface Picture {
  readonly wide: number
  readonly tall: number
  /** Three a pixel, row by row */
  readonly colors: Uint8Array
}

const keyOf = (x: number, y: number): string => `${x},${y}`;

export function takeSnapshot (sim: Sim): Snapshot {
  const people: Point[] = [];
  for (let number = 1, person; (person = sim.person(number)) !== undefined; number++) people.push(person.at);
  return { chunks: new Map(sim.changed().map(({ x, y }) => [keyOf(x, y), sim.look(x, y).front.slice()])), people };
}

/** Draws them all in the same frame, which is what had been changed by the last, so that they can be flipped through */
export function draw (core: Core, seed: bigint, snapshots: readonly Snapshot[]): Picture[] {
  const land = core.start(seed); // as it was made
  const chest = land.person(1)!.at; // which is where the first person starts
  const last = snapshots[snapshots.length - 1];
  const places = [...last.chunks.keys()].map(key => key.split(',').map(Number));
  places.push([Math.floor(chest.x / CHUNK), Math.floor(chest.y / CHUNK)]);
  const [xs, ys] = [places.map(([x]) => x), places.map(([, y]) => y)];
  const [left, top] = [Math.min(...xs), Math.min(...ys)];
  const [across, down] = [Math.max(...xs) - left + 1, Math.max(...ys) - top + 1];
  const [wide, tall] = [across * CHUNK * SCALE, down * CHUNK * SCALE];

  const pictures = snapshots.map(({ chunks, people }) => {
    const colors = new Uint8Array(wide * tall * 3);
    const fill = ({ x, y }: Point, color: readonly number[]) => {
      const [column, row] = [(x - left * CHUNK) * SCALE, (y - top * CHUNK) * SCALE];
      if (column < 0 || column >= wide || row < 0 || row >= tall) return; // someone who has yet to change anything
      for (let i = 0; i < SCALE * SCALE; i++) colors.set(color, ((row + Math.floor(i / SCALE)) * wide + column + i % SCALE) * 3);
    };
    for (let chunkY = top; chunkY < top + down; chunkY++) {
      for (let chunkX = left; chunkX < left + across; chunkX++) {
        const { front: made, back } = land.look(chunkX, chunkY);
        const front = chunks.get(keyOf(chunkX, chunkY)) ?? made;
        for (let i = 0; i < front.length; i++) {
          const color = front[i] === made[i] ? colorOf(front[i], back[i]) : front[i] === 0 ? DUG : BUILT;
          fill({ x: chunkX * CHUNK + i % CHUNK, y: chunkY * CHUNK + Math.floor(i / CHUNK) }, color);
        }
      }
    }
    for (const at of people) fill(at, PERSON);
    fill(chest, CHEST);
    return { wide, tall, colors };
  });
  land.free();
  return pictures;
}

export function toPng ({ wide, tall, colors }: Picture): Buffer {
  const part = (type: string, data: Uint8Array): Buffer => {
    const body = Buffer.concat([Buffer.from(type), data]);
    const [length, check] = [Buffer.alloc(4), Buffer.alloc(4)];
    length.writeUInt32BE(data.length);
    check.writeUInt32BE(crc32(body));
    return Buffer.concat([length, body, check]);
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(wide, 0);
  header.writeUInt32BE(tall, 4);
  header.set([8, 2], 8); // bits a color, and red, green and blue
  const rows = Buffer.alloc((wide * 3 + 1) * tall); // each starts with a 0, for no filter
  for (let y = 0; y < tall; y++) rows.set(colors.subarray(y * wide * 3, (y + 1) * wide * 3), y * (wide * 3 + 1) + 1);
  return Buffer.concat([Buffer.from('\x89PNG\r\n\x1a\n', 'latin1'), part('IHDR', header), part('IDAT', deflateSync(rows)), part('IEND', new Uint8Array())]);
}
