import type { Camera } from './camera.ts';
import { drawDigger } from './digger.ts';
import { reducedMotion } from './dom.ts';
import type { Game } from './game.ts';
import { BRIGHTEST } from './light.ts';
import { drawCreature, drawTile, itemColors, skyColor } from './looks.ts';
import { pose, type Pose } from './pose.ts';
import type { Point } from './world.ts';

const GLOW = 6; // how far the digger can see in the dark, in tiles
const GLOW_LEVEL = 9; // and how brightly, close by
const EASE = 1; // levels of light a second
const EYES = 14; // how far off eyes start to show in the dark, which is no further than one can turn up
const EYES_CLEAR = 9; // and show fully
const HURT = '#e2503f'; // and for a job that can't be done
const jobColors = { dig: '#ffd75e', place: '#ffffff', walk: '#ffffff' };

/** From 0 for fully lit to 1 for black, with what the digger can see close by. The eye gets used to a little less light. */
function darkness (level: number, x: number, y: number, digger: Point): number {
  const [across, down] = [x - digger.x, y - digger.y];
  const near = across * across + down * down; // the root is slow, and most tiles are too far to need it
  const glow = near < GLOW * GLOW ? GLOW_LEVEL * (1 - Math.sqrt(near) / GLOW) : 0;
  return (1 - Math.max(glow, level) / BRIGHTEST) ** 1.5;
}

export class Renderer {
  readonly canvas = document.createElement('canvas');
  private shown = new Float32Array(); // the light as drawn, which eases to each new level so the sky doesn't step
  private drawn: { world: Game['world'], clock: number } | undefined; // the last time
  private digger: Pose | undefined; // as last drawn, for which way they face

  /** The pulse is how bright the sign of the relic is at this moment, and hurt how fresh an injury is, both from 0 to 1 */
  draw (game: Game, camera: Camera, pulse: number, hurt = 0): void {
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
    const { light } = game;
    const sky = skyColor(game.clock);
    if (this.drawn?.world !== world) {
      this.shown = new Float32Array(world.tiles.length).fill(-BRIGHTEST);
      this.drawn = { world, clock: game.clock };
      this.digger = undefined;
    }
    const ease = EASE * (game.clock - this.drawn.clock);
    this.drawn.clock = game.clock;
    const left = (x: number): number => Math.round(camera.toScreen(x, 0).x * scale);
    const top = (y: number): number => Math.round(camera.toScreen(0, y).y * scale);
    const [first, last] = [camera.toWorld(0, 0), camera.toWorld(width, height)];
    for (let y = Math.max(0, Math.floor(first.y)); y < Math.min(world.height, last.y); y++) {
      for (let x = Math.max(0, Math.floor(first.x)); x < Math.min(world.width, last.x); x++) {
        const dark = darkness(this.lit(light.get(x, y), y * world.width + x, ease), x, y, position);
        drawTile(context, world, x, y, [left(x), top(y), left(x + 1) - left(x), top(y + 1) - top(y)], sky, dark, camera.zoom);
      }
    }

    const size = camera.zoom * scale;
    const line = Math.max(1, size / 12);
    context.lineWidth = line;
    for (const { kind, x, y, blocked, route } of game.jobs) {
      context.fillStyle = context.strokeStyle = blocked && route === undefined ? HURT : jobColors[kind];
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

    for (const { kind, walker } of game.creatures.list) {
      const at = walker.position;
      const far = Math.hypot(at.x - position.x, at.y - position.y);
      const eyes = Math.max(0, Math.min(1, (EYES - far) / (EYES - EYES_CLEAR)));
      drawCreature(context, kind, [left(at.x), top(at.y), size, size], darkness(light.get(walker.x, walker.y), at.x, at.y, position), eyes);
    }
    const { driving } = game;
    if (driving !== undefined) {
      const at = driving.creature.walker.position;
      context.fillStyle = context.strokeStyle = jobColors.dig;
      context.strokeRect(left(at.x) + line / 2, top(at.y) + line / 2, size - line, size - line);
      context.globalAlpha = 0.6;
      context.fillRect(left(at.x), top(at.y + 1 - driving.done), size, driving.done * size);
      context.globalAlpha = 1;
    }

    const { x, y } = position;
    this.digger = pose(game, this.digger, reducedMotion());
    drawDigger(context, this.digger, [left(x), top(y), left(x + 1) - left(x), top(y + 1) - top(y)], camera.zoom);

    const { hint } = game;
    if (hint > 0) {
      // Around the edges, the same on every side, so it doesn't point anywhere
      this.edges(context, itemColors.relic, 0.8 - 0.3 * hint, pulse * (0.3 + 0.35 * hint));
    }
    if (hurt > 0) {
      this.edges(context, HURT, 0.4, 0.8 * hurt);
    }
  }

  /** Colors the edges of the view, clear from the middle out to a part of the way */
  private edges (context: CanvasRenderingContext2D, color: string, from: number, alpha: number): void {
    const { width, height } = this.canvas;
    context.setTransform(width / 2, 0, 0, height / 2, width / 2, height / 2);
    const edge = context.createRadialGradient(0, 0, from, 0, 0, 1.3);
    edge.addColorStop(0, `${color}00`);
    edge.addColorStop(1, color);
    context.fillStyle = edge;
    context.globalAlpha = alpha;
    context.fillRect(-1, -1, 2, 2);
    context.globalAlpha = 1;
  }

  /** The light to draw a tile with. A step of one level is eased into, and anything bigger shows at once. */
  private lit (level: number, place: number, ease: number): number {
    const off = level - this.shown[place];
    return this.shown[place] = Math.abs(off) > 1 ? level : this.shown[place] + Math.max(-ease, Math.min(ease, off));
  }
}
