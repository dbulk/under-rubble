/** Shows what someone means to do, in words and over the world. For development only, like the rest of core.html. */
import type { Person, Plan, Point } from './core.ts';

const MOST_LINES = 12; // jobs written out
const LEGIBLE = 12; // pixels a tile, before the jobs are numbered
const PATH = '#ff5fa2';
const JOB_COLORS = { walk: '#7fd1ff', dig: '#ffffff', unload: '#e0803a', place: '#9be37a', clear: '#ffd94f' } as const;

/** What they're at, and what comes after it */
export function planLines (person: Person, { path, jobs, closest, tries, sight }: Plan): string[] {
  const { doing, at, to } = person;
  const lines = [
    `at ${at.x}, ${at.y}, ${doing === 'nothing' ? 'doing nothing' : `${doing} ${to.x}, ${to.y}`}`,
    `sees ${sight} tiles`,
    `${path.length} steps planned, ${jobs.length} jobs`
  ];
  if (closest !== undefined) lines.push(`got within about ${closest} steps, and has looked ${tries} times since without getting closer`);
  else if (jobs[0]?.kind === 'place' && tries > 0) lines.push(`has waited ${tries} ticks for someone in the way`);
  for (const [i, { kind, x, y, material, size }] of jobs.slice(0, MOST_LINES).entries()) {
    lines.push(`${i + 1}. ${kind} ${x}, ${y}${material === undefined ? '' : ` ${material}`}${size === undefined ? '' : `, ${size.wide} by ${size.tall}`}`);
  }
  if (jobs.length > MOST_LINES) lines.push(`and ${jobs.length - MOST_LINES} more`);
  return lines;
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
