import { reducedMotion } from './dom.ts';
import type { Backdrop } from './start.ts';

/** Draws a moment, by the time in seconds, over a canvas of this size */
export type Paint = (context: CanvasRenderingContext2D, width: number, height: number, time: number) => void;

/** A canvas that moves behind the start screen, and holds still for reduced motion */
export class Scene implements Backdrop {
  readonly element = document.createElement('canvas');
  private readonly paint: Paint;
  private readonly still: number;
  private readonly stillness = matchMedia('(prefers-reduced-motion: reduce)');
  private readonly resizing = new ResizeObserver(() => { this.draw(); });
  private request: number | undefined;
  private lastFrame: number | undefined;
  private time: number;

  /** It starts at the moment called still, and stays there for reduced motion */
  constructor (still: number, paint: Paint) {
    this.still = still;
    this.time = still;
    this.paint = paint;
  }

  start (): void {
    this.stop();
    this.resizing.observe(this.element);
    this.stillness.addEventListener('change', this.run);
    this.run();
  }

  stop (): void {
    this.cancel();
    this.resizing.disconnect();
    this.stillness.removeEventListener('change', this.run);
  }

  /** Draws the moment it's at. Call it when pictures have loaded, as nothing else would while it's still. */
  draw (): void {
    const { clientWidth: width, clientHeight: height } = this.element;
    const context = this.element.getContext('2d');
    if (context === null || width === 0 || height === 0) {
      return;
    }
    const scale = window.devicePixelRatio;
    const [across, down] = [Math.round(width * scale), Math.round(height * scale)];
    if (this.element.width !== across || this.element.height !== down) {
      this.element.width = across;
      this.element.height = down;
    }
    context.setTransform(scale, 0, 0, scale, 0, 0);
    context.clearRect(0, 0, width, height);
    context.save();
    this.paint(context, width, height, this.time);
    context.restore();
  }

  private readonly run = (): void => {
    this.cancel();
    if (reducedMotion()) {
      this.time = this.still;
      this.draw();
    } else {
      this.request = requestAnimationFrame(this.frame);
    }
  };

  private readonly frame = (now: number): void => {
    // A long gap, such as another tab, is skipped
    this.time += Math.min(0.1, Math.max(0, now - (this.lastFrame ?? now)) / 1000);
    this.lastFrame = now;
    this.draw();
    this.request = requestAnimationFrame(this.frame);
  };

  private cancel (): void {
    this.lastFrame = undefined;
    if (this.request !== undefined) {
      cancelAnimationFrame(this.request);
      this.request = undefined;
    }
  }
}
