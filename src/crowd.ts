import { CHUNK, ROLES, TILES, type Order, type Role, type Sim } from './core.ts';

export const APART = 5; // tiles between them at the start

/** As many people of each role as the next, for so many people */
export function split (count: number): Role[] {
  const roles = ROLES.filter(role => role !== 'none');
  return Array.from({ length: count }, (_, i) => roles[i % roles.length]);
}

/** Has a crowd join a new world, on both sides of the chest, numbered from 2. Those given no role are idle until
 * they get one. */
export function joinCrowd (sim: Sim, count: number, roles: readonly Role[], order: (order: Order) => void): void {
  const tick = sim.now() + 1;
  for (let i = 0; i < count; i++) {
    const x = (i % 2 === 0 ? 1 : -1) * (Math.floor(i / 2) + 1) * APART;
    order({ tick, person: 0, kind: 'join', x, y: ground(sim, x) - 1 });
  }
  roles.forEach((role, i) => { order({ tick, person: 2 + i, kind: 'role', x: 0, y: 0, role }); });
}

/** The first row of ground in a column, past any tree */
export function ground (sim: Sim, x: number): number {
  const above = (['air', 'trunk', 'leaves', 'fruit', 'sapling', 'sprout', 'grain'] as const).map(tile => TILES.indexOf(tile));
  const chunkX = Math.floor(x / CHUNK);
  for (let chunkY = -4; ; chunkY++) { // higher than any hill
    const { front } = sim.look(chunkX, chunkY);
    for (let y = 0; y < CHUNK; y++) {
      const tile = front[y * CHUNK + x - chunkX * CHUNK];
      if (!above.includes(tile)) return chunkY * CHUNK + y;
    }
  }
}
