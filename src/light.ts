/** What's lit on screen, by the same rule as core/src/light.hpp. For development only, like the rest of core.html. */
import { CHUNK, TILES } from './core.ts';
import { keyOf, type Piece } from './watch.ts';

/** Open tiles from a torch or the sky */
export const LIGHT_REACH = 8;
const SIDE = CHUNK + 2 * LIGHT_REACH;
const SOLID = new Set((['earth', 'stone', 'coal', 'copper', 'iron', 'granite', 'bedrock', 'planks'] as const).map(tile => TILES.indexOf(tile)));

/** Whether each tile of a chunk is lit, row by row, going by it and those around it that are there to be seen */
export function lightIn (chunkX: number, chunkY: number, chunks: ReadonlyMap<string, Piece>): boolean[] {
  const open = new Uint8Array(SIDE * SIDE);
  const lit = new Uint8Array(SIDE * SIDE);
  let edge: number[] = []; // the furthest that light has got to
  const [left, top] = [chunkX * CHUNK - LIGHT_REACH, chunkY * CHUNK - LIGHT_REACH];
  const shine = (place: number): void => {
    if (open[place] === 0 || lit[place] === 1) return;
    lit[place] = 1;
    edge.push(place);
  };
  for (let y = chunkY - 1; y <= chunkY + 1; y++) {
    for (let x = chunkX - 1; x <= chunkX + 1; x++) {
      const chunk = chunks.get(keyOf(x, y));
      if (chunk === undefined) continue;
      const [across, down] = [x * CHUNK - left, y * CHUNK - top];
      for (let row = Math.max(0, -down); row < Math.min(CHUNK, SIDE - down); row++) {
        for (let column = Math.max(0, -across); column < Math.min(CHUNK, SIDE - across); column++) {
          const from = row * CHUNK + column;
          const place = (row + down) * SIDE + column + across;
          open[place] = SOLID.has(chunk.front[from]) ? 0 : 1;
          if (chunk.back[from] === 0) shine(place);
        }
      }
      for (const thing of chunk.things) {
        const [column, row] = [thing.x - left, thing.y - top];
        if (thing.what === 'torch' && column >= 0 && column < SIDE && row >= 0 && row < SIDE) shine(row * SIDE + column);
      }
    }
  }
  for (let away = 0; away < LIGHT_REACH; away++) {
    const from = edge;
    edge = [];
    for (const place of from) {
      const column = place % SIDE;
      if (column > 0) shine(place - 1);
      if (column < SIDE - 1) shine(place + 1);
      if (place >= SIDE) shine(place - SIDE);
      if (place < SIDE * (SIDE - 1)) shine(place + SIDE);
    }
  }
  return Array.from({ length: CHUNK * CHUNK }, (_, i) =>
    lit[(Math.floor(i / CHUNK) + LIGHT_REACH) * SIDE + i % CHUNK + LIGHT_REACH] === 1);
}
