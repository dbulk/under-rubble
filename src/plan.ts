/** Shows what someone means to do, in words and over the world. For development only, like the rest of core.html. */
import type { Need, Person, Plan, Point } from './core.ts';

const LEGIBLE = 12; // pixels a tile, before the jobs are numbered
const PATH = '#ff5fa2';
export const JOB_COLORS = { walk: '#7fd1ff', dig: '#ffffff', unload: '#e0803a', place: '#9be37a', clear: '#ffd94f', gather: '#5fc46b', craft: '#e24a3a', make: '#d9a55f', wall: '#9be37a', fetch: '#e0803a', build: '#c79bff', home: '#ff9bd0', hall: '#ffb38a', stairs: '#e8c46a', shaft: '#d8b25a', tunnel: '#c9a27a', steps: '#b8926a', sleep: '#8f9bff', eat: '#ff7a6b', pick: '#ffb0a6', field: '#ecce54' } as const;

/** What they're at, and how it goes */
export interface Summary {
  readonly doing: string
  /** Names and values */
  readonly facts: readonly (readonly [string, string])[]
  /** Whether they're having trouble, or gave up on something */
  readonly note: string | undefined
}

/** What someone is doing while they meet a need, by the way they do */
const MEETING = { 'house-bed': 'Asleep in a bed, indoors', bed: 'Asleep in a bed, with no house', house: 'Asleep on a floor indoors', ground: 'Asleep on the ground', grain: 'Eating grain off the ground', 'chest-grain': 'Eating grain from the chest', 'bag-grain': 'Eating grain they brought', fruit: 'Eating fruit off the ground', 'chest-fruit': 'Eating fruit from the chest', 'bag-fruit': 'Eating fruit they brought' } as const;
/** From this much of a need, as a percentage, it shows. It's where people start to get slower. */
export const SHOWS = 50;

export function summary ({ doing, at, to, tool, role, needs }: Person, { path, jobs, closest, tries, waited, sight, slower, gaveUp }: Plan): Summary {
  if (doing === 'dead') return { doing: 'Starved', facts: [['At', `${at.x}, ${at.y}`]], note: undefined };
  const [first] = jobs;
  const idle = first?.kind === 'fetch' && first.material !== undefined ? `Waiting for ${first.material}` : 'Doing nothing'; // as fetching what's there takes no time
  let note: string | undefined;
  if (waited > 0) note = `Has waited ${waited} ${waited === 1 ? 'tick' : 'ticks'} for someone in the way`;
  else if (tries > 0) note = `Looked ${tries} ${tries === 1 ? 'time' : 'times'} without getting closer`;
  else if (gaveUp) note = `Gave up on the ${gaveUp.goal} at ${gaveUp.x}, ${gaveUp.y}, at tick ${gaveUp.tick}: ${gaveUp.lacks === undefined ? 'got no further with it' : `couldn't get any ${gaveUp.lacks}`}`;
  return {
    doing: doing === 'nothing' ? idle : doing === 'crafting' ? 'Crafting' : doing === 'sleeping' ? MEETING[first?.way ?? 'ground'] : doing === 'eating' ? MEETING[first?.way ?? 'fruit'] : `${doing[0].toUpperCase()}${doing.slice(1)} ${to.x}, ${to.y}`,
    facts: [['Role', role], ['At', `${at.x}, ${at.y}`], ['Digs with', tool === 'hands' ? 'bare hands' : `${tool} pickaxe`], ...(Object.entries(needs) as [Need, number][]).map(([need, much]) => [`${need[0].toUpperCase()}${need.slice(1)}`, `${much}%`] as const), ...slower === 0 ? [] : [['Works', `${slower}% slower`] as const], ['Steps planned', String(path.length)], ['Sees', `${sight} tiles`], ...closest === undefined ? [] : [['Got within about', `${closest} steps`] as const]],
    note
  };
}

/** How to get from tiles in the world to pixels on the canvas */
export interface View {
  readonly across: (x: number) => number
  readonly down: (y: number) => number
  /** Pixels a tile */
  readonly scale: number
}

/** Their way as a line from where they're drawn, their jobs as numbered boxes, and when they dig, how far they see */
export function drawPlan (context: CanvasRenderingContext2D, { across, down, scale }: View, person: Person, corner: Point, { path, jobs, sight }: Plan): void {
  const outline = (x: number, y: number, wide: number, tall = wide) => {
    context.strokeRect(across(x), down(y), across(x + wide) - across(x), down(y + tall) - down(y));
  };
  context.save();
  context.lineWidth = Math.max(1, scale / 10);
  context.lineJoin = 'round';

  if (jobs[0]?.kind === 'dig' || jobs[0]?.kind === 'clear') {
    context.strokeStyle = 'rgb(255 255 255 / 0.35)';
    context.setLineDash([scale / 2, scale / 2]);
    outline(person.at.x - sight, person.at.y - sight, 2 * sight + 1);
    context.setLineDash([]);
  }

  context.strokeStyle = PATH;
  context.beginPath();
  context.moveTo(across(corner.x + 0.5), down(corner.y + 0.5));
  if (person.doing === 'moving') context.lineTo(across(person.to.x + 0.5), down(person.to.y + 0.5));
  for (const { x, y } of path) context.lineTo(across(x + 0.5), down(y + 0.5));
  context.stroke();

  context.font = `bold ${Math.round(scale * 0.8)}px ui-monospace, monospace`;
  context.textAlign = 'center';
  context.textBaseline = 'middle';
  const numbered = new Set<string>(); // the first job in a tile is the one whose number shows
  for (const [i, { kind, x, y, size }] of jobs.entries()) {
    const key = `${x},${y}`;
    if (numbered.has(key) && size === undefined) continue;
    numbered.add(key);
    context.strokeStyle = context.fillStyle = JOB_COLORS[kind];
    context.globalAlpha = i === 0 ? 1 : 0.6;
    outline(x, y, size?.wide ?? 1, size?.tall ?? 1);
    if (scale >= LEGIBLE * devicePixelRatio) context.fillText(String(i + 1), across(x + 0.5), down(y + 0.5), scale);
  }
  context.restore();
}
