/** Lists what someone has on them. For development only, like the rest of core.html. */
import type { Carried, Material } from './core.ts';

/** How many things and how much room is left, then how many of each material, the most first */
export function carriedLines ({ slots, stacks }: Carried): string[] {
  const counts = new Map<Material, number>(); // as one material can fill several slots
  for (const { material, count } of stacks) counts.set(material, (counts.get(material) ?? 0) + count);
  const total = stacks.reduce((sum, { count }) => sum + count, 0);
  return [
    `carrying ${total}, ${slots - stacks.length} of ${slots} slots left`,
    ...[...counts].sort(([, a], [, b]) => b - a).map(([material, count]) => `${count} ${material}`)
  ];
}
