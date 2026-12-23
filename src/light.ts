import { TILES } from './tiles.ts';
import type { World } from './world.ts';

export const BRIGHTEST = 15;
const FADE = 1; // for each open tile it passes into
const SOLID_FADE = 4; // so only the faces of walls are lit

/** How bright each tile is, from 0 to BRIGHTEST. It comes from the world and the sky, so it isn't saved. */
export class Light {
  private levels = new Uint8Array();
  private world: World | undefined;
  private changes = -1; // to the world, when last worked out
  private sky = 0; // and how bright open sky was

  /** Works it out again if the world or the sky has changed */
  update (world: World, sky = BRIGHTEST): void {
    if (this.world === world && this.changes === world.changes && this.sky === sky) {
      return;
    }
    this.sky = sky;
    this.world = world;
    this.changes = world.changes;
    const { width, height, tiles } = world;
    const levels = this.levels = new Uint8Array(tiles.length);
    const found = Array.from({ length: BRIGHTEST + 1 }, (): number[] => []); // tiles to spread from, by level
    const reach = (x: number, y: number, level: number): void => {
      const place = y * width + x;
      if (level > levels[place]) {
        levels[place] = level;
        found[level].push(place);
      }
    };
    for (let y = 0; y < height; y++) {
      for (let x = 0; x < width; x++) {
        const { solid, glow = 0 } = TILES[world.get(x, y)];
        reach(x, y, solid || world.underground(x, y) ? glow : Math.max(glow, sky));
      }
    }
    // Brightest first, so each tile is spread from once
    for (let level = BRIGHTEST; level > 0; level--) {
      for (const place of found[level]) {
        if (levels[place] !== level) {
          continue; // something brighter got there
        }
        const [x, y] = [place % width, Math.floor(place / width)];
        for (const [across, down] of [[x - 1, y], [x + 1, y], [x, y - 1], [x, y + 1]]) {
          if (world.has(across, down)) {
            reach(across, down, level - (world.solid(across, down) ? SOLID_FADE : FADE));
          }
        }
      }
    }
  }

  get (x: number, y: number): number {
    return this.world === undefined ? 0 : this.levels[y * this.world.width + x];
  }
}
