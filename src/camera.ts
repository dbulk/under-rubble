import type { Point } from './world.ts';

const SMALLEST = 6; // pixels a tile
const LARGEST = 80;

const clamp = (value: number, least: number, most: number): number => Math.min(most, Math.max(least, value));

/** What part of the world shows. Places on the screen are in pixels from its corner, and in the world in tiles. */
export class Camera {
  /** In the middle of the screen */
  x = 0;
  y = 0;
  /** Pixels a tile */
  zoom = 32;
  width = 0;
  height = 0;
  private readonly world: { readonly width: number, readonly height: number };

  constructor (world: { readonly width: number, readonly height: number }) {
    this.world = world;
  }

  /** The place in the world under one on the screen */
  toWorld (x: number, y: number): Point {
    return { x: this.x + (x - this.width / 2) / this.zoom, y: this.y + (y - this.height / 2) / this.zoom };
  }

  toScreen (x: number, y: number): Point {
    return { x: (x - this.x) * this.zoom + this.width / 2, y: (y - this.y) * this.zoom + this.height / 2 };
  }

  center (x: number, y: number): void {
    this.x = clamp(x, 0, this.world.width);
    this.y = clamp(y, 0, this.world.height);
  }

  /** Moves the world by this many pixels */
  drag (dx: number, dy: number): void {
    this.center(this.x - dx / this.zoom, this.y - dy / this.zoom);
  }

  /** Zooms, keeping what's at this place on the screen where it is */
  zoomAt (factor: number, x: number, y: number): void {
    const before = this.toWorld(x, y);
    this.zoom = clamp(this.zoom * factor, SMALLEST, LARGEST);
    const after = this.toWorld(x, y);
    this.center(this.x + before.x - after.x, this.y + before.y - after.y);
  }
}
