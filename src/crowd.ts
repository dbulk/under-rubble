import { CHUNK, ROLES, TILES, type Order, type Role, type Sim } from './core.ts';

export const TOGETHER = 8; // columns from the chest that a crowd starts within, on both sides, however many they are

/** How much of a crowd each role gets, next to the others */
export type Shares = Readonly<Record<Role, number>>;

/** One farmer feeds dozens, and more only take up land */
export const USUAL: Shares = { none: 0, builder: 3, miner: 6, farmer: 1 };

/** A role for each of so many people, mixed so that no side or distance from the chest gets more of one. With no shares
 * at all everyone is idle. */
export function split (count: number, shares: Shares = USUAL): Role[] {
  const all = ROLES.reduce((sum, role) => sum + shares[role], 0);
  if (all === 0) return Array<Role>(count).fill('none');
  const given: Record<Role, number> = { none: 0, builder: 0, miner: 0, farmer: 0 };
  return Array.from({ length: count }, (_, i) => {
    // Whichever is furthest behind what it should have by now
    const behind = (role: Role) => shares[role] * (i + 1) - given[role] * all;
    const next = ROLES.reduce((most, role) => behind(role) > behind(most) ? role : most);
    given[next]++;
    return next;
  });
}

/** As they are in the address, such as builder:3,miner:6 */
export function writeShares (shares: Shares): string {
  return ROLES.filter(role => shares[role] > 0).map(role => `${role}:${shares[role]}`).join(',');
}

/** Those that aren't there get nothing. Without any text it's the usual. */
export function readShares (text: string | null): Shares {
  if (text === null) return USUAL;
  const shares = { none: 0, builder: 0, miner: 0, farmer: 0 };
  for (const part of text.split(',')) {
    const [name, share] = part.split(':');
    const role = ROLES.find(each => each === name);
    if (role !== undefined && /^\d{1,6}$/.test(share)) shares[role] = Number(share);
  }
  return shares;
}

/** Has a crowd join a new world, all of them by the chest, numbered from 2. Those given no role are idle until
 * they get one. */
export function joinCrowd (sim: Sim, count: number, roles: readonly Role[], order: (order: Order) => void): void {
  const tick = sim.now() + 1;
  for (let i = 0; i < count; i++) {
    const x = (i % 2 === 0 ? 1 : -1) * (Math.floor(i / 2) % TOGETHER + 1);
    order({ tick, person: 0, kind: 'join', x, y: ground(sim, x) - 1 });
  }
  roles.forEach((role, i) => {
    if (role !== 'none') order({ tick, person: 2 + i, kind: 'role', x: 0, y: 0, role });
  });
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
