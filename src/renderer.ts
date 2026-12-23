import type { Camera } from './camera.ts';
import type { Game } from './game.ts';
import { BRIGHTEST, Light } from './light.ts';
import { drawTile, itemColors, skyColor } from './looks.ts';

const GLOW = 6; // how far the digger can see in the dark, in tiles
const GLOW_LEVEL = 9; // and how brightly, close by
const EASE = 1; // levels of light a second
const jobColors = { dig: '#ffd75e', place: '#ffffff', walk: '#ffffff' };

export class Renderer {
  readonly canvas = document.createElement('canvas');
  private readonly light = new Light();
  private shown = new Float32Array(); // the light as drawn, which eases to each new level so the sky doesn't step
  private drawn: { world: Game['world'], clock: number } | undefined; // the last time

  /** The pulse is how bright the sign of the relic is at this moment, from 0 to 1 */
  draw (game: Game, camera: Camera, pulse: number): void {
    const { canvas } = this;
    const { clientWidth: width, clientHeight: height } = canvas;
    const context = canvas.getContext('2d');
    if (context === null || width === 0 || height === 0) {
      return;
    }
    const scale = window.devicePixelRatio;
    const [across, down] = [Math.round(width * scale), Math.round(height * scale)];
    if (canvas.width !== across || canvas.height !== down) {
      canvas.width = across;
      canvas.height = down;
    }
    camera.width = width;
    camera.height = height;
    context.setTransform(1, 0, 0, 1, 0, 0);
    context.fillStyle = '#15120f'; // past the edge of the world
    context.fillRect(0, 0, across, down);

    // Whole pixels of the screen, so there are no seams between tiles
    const { world, position } = game;
    this.light.update(world, game.daylight);
    const sky = skyColor(game.clock);
    if (this.drawn?.world !== world) {
      this.shown = new Float32Array(world.tiles.length).fill(-BRIGHTEST);
      this.drawn = { world, clock: game.clock };
    }
    const ease = EASE * (game.clock - this.drawn.clock);
    this.drawn.clock = game.clock;
    const left = (x: number): number => Math.round(camera.toScreen(x, 0).x * scale);
    const top = (y: number): number => Math.round(camera.toScreen(0, y).y * scale);
    const [first, last] = [camera.toWorld(0, 0), camera.toWorld(width, height)];
    for (let y = Math.max(0, Math.floor(first.y)); y < Math.min(world.height, last.y); y++) {
      for (let x = Math.max(0, Math.floor(first.x)); x < Math.min(world.width, last.x); x++) {
        const glow = GLOW_LEVEL * (1 - Math.hypot(x - position.x, y - position.y) / GLOW);
        const dark = (1 - Math.max(0, glow, this.lit(x, y, world.width, ease)) / BRIGHTEST) ** 1.5; // the eye gets used to a little less
        drawTile(context, world, x, y, [left(x), top(y), left(x + 1) - left(x), top(y + 1) - top(y)], sky, dark);
      }
    }

    const size = camera.zoom * scale;
    const line = Math.max(1, size / 12);
    context.lineWidth = line;
    for (const { kind, x, y, blocked, route } of game.jobs) {
      context.fillStyle = context.strokeStyle = blocked && route === undefined ? '#e2503f' : jobColors[kind];
      context.globalAlpha = 0.35;
      for (const dig of route?.slice(0, -1) ?? []) {
        context.fillRect(left(dig.x), top(dig.y), left(dig.x + 1) - left(dig.x), top(dig.y + 1) - top(dig.y));
      }
      context.globalAlpha = 1;
      context.strokeRect(left(x) + line / 2, top(y) + line / 2, size - line, size - line);
    }
    const { work } = game;
    if (work !== undefined) {
      const { job, at, done } = work;
      context.fillStyle = jobColors[job.kind];
      context.globalAlpha = 0.6;
      context.fillRect(left(at.x), top(at.y + 1 - done), size, done * size);
      context.globalAlpha = 1;
    }

    const { x, y } = position;
    context.fillStyle = '#d8372c';
    context.fillRect(left(x + 0.2), top(y + 0.15), size * 0.6, size * 0.85);

    const { hint } = game;
    if (hint > 0) {
      // Around the edges, the same on every side, so it doesn't point anywhere
      context.setTransform(across / 2, 0, 0, down / 2, across / 2, down / 2);
      const edge = context.createRadialGradient(0, 0, 0.8 - 0.3 * hint, 0, 0, 1.3);
      edge.addColorStop(0, `${itemColors.relic}00`);
      edge.addColorStop(1, itemColors.relic);
      context.fillStyle = edge;
      context.globalAlpha = pulse * (0.3 + 0.35 * hint);
      context.fillRect(-1, -1, 2, 2);
      context.globalAlpha = 1;
    }
  }

  /** The light to draw a tile with. A step of one level is eased into, and anything bigger shows at once. */
  private lit (x: number, y: number, width: number, ease: number): number {
    const place = y * width + x;
    const level = this.light.get(x, y);
    const off = level - this.shown[place];
    return this.shown[place] = Math.abs(off) > 1 ? level : this.shown[place] + Math.max(-ease, Math.min(ease, off));
  }
}
