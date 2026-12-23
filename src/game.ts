import { shuffle, type Random } from './random.ts';

export const COUNT = 9;

export type GameEvent = 'right' | 'wrong' | 'won';

/** The rules: tap the numbers in order. Time is in seconds, and only passes in step(). */
export class Game {
  readonly numbers: readonly number[];
  next = 1;
  time = 0;

  constructor (random: Random) {
    this.numbers = shuffle(Array.from({ length: COUNT }, (_, i) => i + 1), random);
  }

  get won (): boolean {
    return this.next > COUNT;
  }

  /** Higher is better, as the tables put the highest first. Never quite 10,000. */
  get score (): number {
    return this.won ? Math.round(10_000 / (1 + this.time)) : 0;
  }

  step (dt: number): void {
    if (!this.won) {
      this.time += dt;
    }
  }

  tap (number: number): GameEvent | null {
    if (this.won || number < this.next) {
      return null;
    }
    if (number !== this.next) {
      return 'wrong';
    }
    this.next++;
    return this.won ? 'won' : 'right';
  }
}
