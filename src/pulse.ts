const SLOWEST = 6; // seconds from one pulse to the next, when the sign is faint
const QUICKEST = 2.5; // and when it's strong

/** The beat of the sign of the relic, which its light and sound keep to */
export class Pulse {
  private phase = 0; // of the way through a beat

  /** How bright it is now, from 0 to 1. It never quite goes out. */
  get level (): number {
    return 0.25 + 0.75 * Math.sin(Math.PI * this.phase) ** 2;
  }

  /** Moves on by some seconds, and returns whether it has just reached its brightest */
  advance (dt: number, strength: number): boolean {
    if (strength === 0) {
      this.phase = 0;
      return false;
    }
    const before = this.phase;
    const after = before + dt / (SLOWEST - (SLOWEST - QUICKEST) * strength);
    this.phase = after % 1;
    return before < 0.5 && after >= 0.5;
  }
}
