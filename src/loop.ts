export const STEP = 1 / 240;
export const MAX_FRAME = 0.1; // after a hiccup, carry on from where play was instead of catching up

/**
 * Runs a game in steps of a fixed length, however often the screen refreshes, and draws once a frame.
 * Times are in seconds. A step can stop the loop, which then draws that frame and no more.
 */
export class Loop {
  private readonly step: (dt: number) => void;
  private readonly draw: (elapsed: number) => void;
  private request: number | undefined; // the next frame, while it's running
  private lastFrame = 0;
  private unplayed = 0; // real time not yet stepped through

  constructor (step: (dt: number) => void, draw: (elapsed: number) => void) {
    this.step = step;
    this.draw = draw;
  }

  get running (): boolean {
    return this.request !== undefined;
  }

  start (): void {
    this.stop();
    this.lastFrame = performance.now();
    this.unplayed = 0;
    this.request = requestAnimationFrame(this.frame);
  }

  stop (): void {
    if (this.request !== undefined) {
      cancelAnimationFrame(this.request);
      this.request = undefined;
    }
  }

  private readonly frame = (now: number): void => {
    const elapsed = Math.min(MAX_FRAME, Math.max(0, (now - this.lastFrame) / 1000));
    this.lastFrame = now;
    this.unplayed += elapsed;
    for (; this.running && this.unplayed >= STEP; this.unplayed -= STEP) {
      this.step(STEP);
    }
    this.draw(elapsed);
    if (this.running) {
      this.request = requestAnimationFrame(this.frame);
    }
  };
}
