import { BRIGHTEST } from './light.ts';

/** Seconds of play from one morning to the next */
export const DAY = 600;
/** How bright the sky is at night */
export const NIGHT = 7;
/** When the sky starts to darken, is dark, and starts to lighten, in seconds from the morning */
export const DUSK = 330;
export const NIGHTFALL = 390;
export const DAWN = 540;

/** How bright the sky is after this many seconds of play, from NIGHT to BRIGHTEST */
export function daylight (clock: number): number {
  const time = clock % DAY;
  const dark = time < DAWN ? Math.max(0, Math.min(1, (time - DUSK) / (NIGHTFALL - DUSK))) : (DAY - time) / (DAY - DAWN);
  return Math.round(BRIGHTEST - (BRIGHTEST - NIGHT) * dark);
}
