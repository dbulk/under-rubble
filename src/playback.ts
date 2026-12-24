import type { Order, Sim } from './core.ts';
import type { Scenario } from './scenario.ts';

/**
 * Gives a scenario's orders again. Each is given just before its tick, and not all at the start, so that at every
 * tick the simulation is just as it was the first time, and can be kept again from there.
 */
export class Playback {
  private readonly sim: Sim;
  private readonly ticks: number;
  private readonly give: (order: Order) => void;
  private readonly orders: readonly Order[];
  private given = 0;

  constructor (sim: Sim, { ticks, orders }: Scenario, give: (order: Order) => void) {
    this.sim = sim;
    this.ticks = ticks;
    this.give = give;
    this.orders = [...orders].sort((a, b) => a.tick - b.tick); // which keeps those for the same tick in order
  }

  /** To call before each tick */
  before (): void {
    this.giveUntil(this.sim.now() + 1);
  }

  /** To call after each tick. True at the end. By then any orders for later have been given too, as they count
   * towards the hash. */
  after (): boolean {
    if (this.sim.now() < this.ticks) return false;
    this.giveUntil(Infinity);
    return true;
  }

  private giveUntil (tick: number): void {
    while (this.given < this.orders.length && this.orders[this.given].tick <= tick) this.give(this.orders[this.given++]);
  }
}
