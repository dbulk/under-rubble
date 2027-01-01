/** Everyone in the world at once: what they're at, and who to change when some are to get a role. For development only,
 * like the rest of core.html. */
import { ROLES, type Person, type Point, type Role } from './core.ts';

/** What someone is at, in the order they're shown. Waiting is having jobs but doing nothing about them for now. */
export const ACTIVITIES = ['idle', 'waiting', 'working', 'walking', 'sleeping', 'eating'] as const;
export type Activity = typeof ACTIVITIES[number];

const AT: Readonly<Record<Exclude<Person['doing'], 'nothing' | 'dead'>, Activity>> = { moving: 'walking', digging: 'working', placing: 'working', crafting: 'working', sleeping: 'sleeping', eating: 'eating' };

/** Undefined for the dead */
export function activityOf ({ doing, jobs }: Person): Activity | undefined {
  if (doing === 'dead') return undefined;
  if (doing === 'nothing') return jobs === 0 ? 'idle' : 'waiting';
  return AT[doing];
}

/** Some of the people alive: of one role, at one thing, or both. With neither, it's all of them. */
export interface Group {
  readonly role?: Role
  readonly activity?: Activity
}

export function peopleIn (people: readonly Person[], { role, activity }: Group): Person[] {
  return people.filter(person => person.doing !== 'dead' && (role === undefined || person.role === role) && (activity === undefined || activityOf(person) === activity));
}

/** How many there are of each role at each thing */
export function tally (people: readonly Person[]): Record<Role, Record<Activity, number>> {
  const counts = Object.fromEntries(ROLES.map(role => [role, Object.fromEntries(ACTIVITIES.map(activity => [activity, 0]))])) as Record<Role, Record<Activity, number>>;
  for (const person of people) {
    const activity = activityOf(person);
    if (activity !== undefined) counts[person.role][activity]++;
  }
  return counts;
}

/** So many of them, or as many as there are. Those with nothing to do come first, and then the nearest to a place. */
export function pick (people: readonly Person[], count: number, near: Point): Person[] {
  const away = ({ at }: Person) => Math.hypot(at.x - near.x, at.y - near.y);
  const busy = (person: Person) => activityOf(person) === 'idle' ? 0 : 1;
  return [...people].sort((one, other) => busy(one) - busy(other) || away(one) - away(other)).slice(0, count);
}

export interface Change {
  readonly people: readonly number[]
  readonly role: Role
}

/** Who has to change for a role to have so many. They come from those with no role first, and go back to having none. */
export function toReach (people: readonly Person[], role: Exclude<Role, 'none'>, count: number, near: Point): Change {
  const has = peopleIn(people, { role });
  if (count <= has.length) return { people: pick(has, has.length - count, near).map(({ number }) => number), role: 'none' };
  const more = count - has.length;
  const free = pick(peopleIn(people, { role: 'none' }), more, near);
  const others = peopleIn(people, {}).filter(person => person.role !== role && person.role !== 'none');
  return { people: [...free, ...pick(others, more - free.length, near)].map(({ number }) => number), role };
}
