import type { Camera } from './camera.ts';
import type { Game } from './game.ts';
import { drawTile } from './looks.ts';

const jobColors = { dig: '#ffd75e', place: '#ffffff', walk: '#ffffff' };

export class Renderer {
  readonly canvas = document.createElement('canvas');

  draw (game: Game, camera: Camera): void {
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
    const { world } = game;
    const left = (x: number): number => Math.round(camera.toScreen(x, 0).x * scale);
    const top = (y: number): number => Math.round(camera.toScreen(0, y).y * scale);
    const [first, last] = [camera.toWorld(0, 0), camera.toWorld(width, height)];
    for (let y = Math.max(0, Math.floor(first.y)); y < Math.min(world.height, last.y); y++) {
      for (let x = Math.max(0, Math.floor(first.x)); x < Math.min(world.width, last.x); x++) {
        drawTile(context, world, x, y, [left(x), top(y), left(x + 1) - left(x), top(y + 1) - top(y)]);
      }
    }

    const size = camera.zoom * scale;
    const line = Math.max(1, size / 12);
    context.lineWidth = line;
    for (const { kind, x, y, blocked } of game.jobs) {
      context.strokeStyle = blocked ? '#e2503f' : jobColors[kind];
      context.strokeRect(left(x) + line / 2, top(y) + line / 2, size - line, size - line);
    }
    const { work } = game;
    if (work !== undefined) {
      const { job, done } = work;
      context.fillStyle = jobColors[job.kind];
      context.globalAlpha = 0.6;
      context.fillRect(left(job.x), top(job.y + 1 - done), size, done * size);
      context.globalAlpha = 1;
    }

    const { x, y } = game.position;
    context.fillStyle = '#d8372c';
    context.fillRect(left(x + 0.2), top(y + 0.15), size * 0.6, size * 0.85);
  }
}
