export type Random = () => number;

/** A Random that can be saved: one seeded with its state carries on from there */
export interface Seeded extends Random {
  state: number
}

/** Like Math.random, but the same seed always gives the same numbers (mulberry32) */
export function seeded (seed: number): Seeded {
  const next: Seeded = Object.assign(() => {
    const state = next.state = (next.state + 0x6D2B79F5) | 0;
    let t = Math.imul(state ^ (state >>> 15), 1 | state);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  }, { state: seed });
  return next;
}

export function shuffle<T> (items: readonly T[], random: Random): T[] {
  const result = [...items];
  for (let i = result.length - 1; i > 0; i--) {
    const j = Math.floor(random() * (i + 1));
    [result[i], result[j]] = [result[j], result[i]];
  }
  return result;
}
