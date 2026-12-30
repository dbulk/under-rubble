// Shows whether people are any better at what they do: how a crowd with roles spends its time, with several seeds,
// and pictures of what they made. They run in the WebAssembly build, and then the lab plays the same orders again and
// counts, which also checks that both builds come to the same hash.
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';
import { CHUNK, TICKS_PER_SECOND, labOrder, loadCore, type Order, type Role, type Sim } from '../src/core.ts';
import { APART, ground, joinCrowd } from '../src/crowd.ts';
import { draw, takeSnapshot, toPng, type Snapshot } from './picture.ts';

const LADDERS_EVERY = 2 * 60 * TICKS_PER_SECOND; // ticks, for ten to each miner
const BIG_CROWD = ['bench', '1', '4000', 'scatter:999:4096:1024']; // as in how-it-works.md, to compare with

function fail (why: string): never {
  console.error(why);
  process.exit(1);
}

function options () {
  try {
    const { values } = parseArgs({
      options: {
        seeds: { type: 'string', default: '1,2,3,4' },
        miners: { type: 'string', default: '13' },
        builders: { type: 'string', default: '5' },
        farmers: { type: 'string', default: '2' },
        minutes: { type: 'string', default: '20' },
        every: { type: 'string', default: '5' },
        ladders: { type: 'boolean', default: false },
        beds: { type: 'boolean', default: false }
      }
    });
    const [minutes, every] = [values.minutes, values.every].map(Number);
    const counts = { miner: Number(values.miners), builder: Number(values.builders), farmer: Number(values.farmers) };
    const roles = (Object.keys(counts) as (keyof typeof counts)[]).flatMap((role): Role[] => {
      if (!Number.isInteger(counts[role]) || counts[role] < 0) throw new Error(`How many are ${role}s has to be a whole number.`);
      return Array<Role>(counts[role]).fill(role);
    });
    const seeds = values.seeds.split(',');
    if (roles.length === 0 || ![minutes, every].every(number => Number.isInteger(number) && number > 0)) throw new Error('Those have to be whole numbers, from 1.');
    if (!seeds.every(seed => /^\d+$/.test(seed) && BigInt(seed) < 2n ** 64n)) throw new Error('Seeds are whole numbers, with commas between them.');
    return { seeds, roles, minutes, every, ladders: values.ladders, beds: values.beds };
  } catch (error) {
    fail(`${(error as Error).message}
usage: npm run report -- [--seeds 1,2,3,4] [--miners 13] [--builders 5] [--farmers 2] [--minutes 20] [--every 5] [--ladders] [--beds]
  where minutes are of play, with a picture every so many, with --ladders they're given ladders to use, and with
  --beds the first miner, who has nothing else to do, puts out a bed for each of them`);
  }
}

function run (args: readonly string[], input = ''): string {
  const { status, stdout } = spawnSync(fileURLToPath(new URL('run', import.meta.url)), args, {
    input, encoding: 'utf8', stdio: ['pipe', 'pipe', 'inherit'], maxBuffer: 2 ** 26
  });
  if (status !== 0) fail(`core/run ${args[0]} failed.`);
  return stdout;
}

const { seeds, roles, minutes, every, ladders, beds } = options();
const people = roles.length;
run(['wasm']);
const core = await loadCore(readFileSync(new URL('build/wasm/core.wasm', import.meta.url)));
const folder = fileURLToPath(new URL('build/report/', import.meta.url));
rmSync(folder, { recursive: true, force: true });
mkdirSync(folder, { recursive: true });

/** On level ground past where the crowd starts, half of them on each side, so that nobody digs there first */
function putOutBeds (sim: Sim, order: (order: Order) => void): void {
  const give = (kind: Order['kind'], x: number, y: number, material: 'bed') => { order({ tick: 1, person: 1, kind, x, y, material }); };
  for (let given = 0; given < people; given += 10) give('give', 0, 0, 'bed');
  for (const way of [1, -1]) {
    let left = way === 1 ? Math.ceil(people / 2) : Math.floor(people / 2);
    for (let x = way * (Math.ceil(people / 2) * APART + 4); left > 0; x += way) {
      const y = ground(sim, x) - 1;
      const { front } = sim.look(Math.floor(x / CHUNK), Math.floor(y / CHUNK));
      const open = [0, 1].every(across => ground(sim, x + across) - 1 === y) && x % CHUNK !== CHUNK - 1 && x % CHUNK !== -1 &&
        [0, 1].every(across => front[(y - Math.floor(y / CHUNK) * CHUNK) * CHUNK + x + across - Math.floor(x / CHUNK) * CHUNK] === 0);
      if (!open) continue;
      give('place', x, y, 'bed');
      left--;
      x += way;
    }
  }
}

type Counts = Readonly<Record<string, number>>;

function report (seed: string): Counts {
  const sim = core.start(BigInt(seed));
  const orders: string[] = [];
  const order = (order: Order) => { if (sim.order(order)) orders.push(labOrder(order)); };
  if (beds) {
    putOutBeds(sim, order);
    do sim.tick(); while (sim.person(1)!.jobs > 0); // before anyone digs up the way there
  }
  const start = sim.now();
  const ticks = start + minutes * 60 * TICKS_PER_SECOND;
  joinCrowd(sim, people, roles, order);
  const snapshots: Snapshot[] = [];
  const times: number[] = []; // in minutes
  while (sim.now() < ticks) {
    if (ladders && sim.now() % LADDERS_EVERY === 0) {
      // They're numbered from 2, as the first miner has nothing to do
      for (let person = 2; person < 2 + people; person++) order({ tick: sim.now() + 1, person, kind: 'give', x: 0, y: 0, material: 'ladder' });
    }
    sim.tick();
    const time = (sim.now() - start) / 60 / TICKS_PER_SECOND;
    if (time % every !== 0 && time !== minutes) continue;
    snapshots.push(takeSnapshot(sim));
    times.push(time);
  }
  const hash = sim.hash();
  sim.free();
  draw(core, BigInt(seed), snapshots).forEach((picture, i) => {
    writeFileSync(`${folder}seed-${seed}-minute-${String(times[i]).padStart(String(minutes).length, '0')}.png`, toPng(picture));
  });

  const lines = run(['lab', 'report', seed, String(ticks), '-'], orders.join('\n')).trim().split('\n').map(line => line.split(' '));
  const { hash: came, ...counts } = Object.fromEntries(lines) as Record<string, string>;
  if (came !== hash) fail(`Seed ${seed} came to ${came} in the lab, and ${hash} in WebAssembly.`);
  return Object.fromEntries(Object.entries(counts).map(([name, value]) => [name, Number(value)]));
}

const DOING = ['waiting', 'moving', 'digging', 'placing', 'crafting', 'sleeping', 'eating'];
const on = (counts: Counts, ...errands: string[]): number =>
  errands.flatMap(errand => DOING.map(doing => counts[`${errand}-${doing}`])).reduce((sum, ticks) => sum + ticks, 0);
const all = (counts: Counts): number => on(counts, 'nothing', 'work', 'home', 'back', 'wood', 'rest');
const percent = (part: number, whole: number): string => whole === 0 ? '-' : `${(part / whole * 100).toFixed(1)}%`;
const each = (sum: number, count: number): string => count === 0 ? '-' : (sum / count).toFixed(1);

const ROWS: readonly (readonly [name: string, value: (counts: Counts) => string] | undefined)[] = [
  ['time on trips to the chest and back', counts => percent(on(counts, 'home', 'back'), all(counts))],
  ['  going home', counts => percent(on(counts, 'home'), all(counts))],
  ['  coming back', counts => percent(on(counts, 'back'), all(counts))],
  ['time on trips for wood', counts => percent(on(counts, 'wood'), all(counts))],
  ['time working', counts => percent(on(counts, 'work'), all(counts))],
  ['time asleep', counts => percent(counts['rest-sleeping'], all(counts))],
  ['time eating', counts => percent(counts['rest-eating'], all(counts))],
  ['time going to sleep or eat, or for food', counts => percent(on(counts, 'rest') - counts['rest-sleeping'] - counts['rest-eating'], all(counts))],
  ['time with nothing to do', counts => percent(on(counts, 'nothing'), all(counts))],
  undefined,
  ['of the time going home, digging', counts => percent(counts['home-digging'], on(counts, 'home'))],
  ['  moving', counts => percent(counts['home-moving'], on(counts, 'home'))],
  ['  placing', counts => percent(counts['home-placing'], on(counts, 'home'))],
  undefined,
  ['trips home', counts => String(counts.trips)],
  ['  by a way already open', counts => percent(counts.open, counts.trips)],
  ['  by mending one, with 10 tiles or fewer', counts => percent(counts.mended, counts.trips)],
  ['  given up on', counts => percent(counts.trips - counts.arrived, counts.trips)],
  ['tiles dug on each', counts => each(counts['dug-on-trips'], counts.trips)],
  ['tiles placed on each', counts => each(counts['placed-on-trips'], counts.trips)],
  undefined,
  ['tiles dug', counts => String(counts.dug)],
  ['  on the way home', counts => percent(counts['dug-home'], counts.dug)],
  ['  lost', counts => percent(counts.lost, counts.dug)],
  ['pickaxes made', counts => String(counts.tools)],
  ['workbenches made', counts => String(counts.benches)],
  ['fruit planted', counts => String(counts.planted)],
  ['fruit eaten', counts => String(counts.eaten)],
  ['  that they had brought', counts => percent(counts.brought, counts.eaten)],
  ['  tiles down they were with that', counts => each(counts['brought-down'], counts.brought)],
  ['starved', counts => String(counts.died)],
  ['  the first, after so many minutes', counts => counts['first-died'] === 0 ? '-' : (counts['first-died'] / 60 / TICKS_PER_SECOND).toFixed(1)],
  ['trees within 160 tiles at the end', counts => String(counts.trees)],
  ['  fruit on the ground there', counts => String(counts.lying)],
  ['  fruit in the chest', counts => String(counts.stored)],
  ['work slowed by being tired and hungry', counts => percent(counts.slowed / 100, all(counts))],
  ['tiles in the chest', counts => String(counts.hauled)],
  ['beds', counts => String(counts.beds)],
  ['  enough for all, after so many minutes', counts => counts.housed === 0 ? '-' : (counts.housed / 60 / TICKS_PER_SECOND).toFixed(1)],
  ['stray tiles above ground', counts => String(counts.strays)],
  undefined,
  ['average tick, in ms', counts => counts['average-ms'].toFixed(4)],
  ['worst tick, in ms', counts => counts['worst-ms'].toFixed(2)]
];

const results = seeds.map(report);
// For all of them together, so that a seed with more trips counts for more. Only times aren't sums.
const total = Object.fromEntries(Object.keys(results[0]).map(name => {
  const values = results.map(counts => counts[name]);
  const sum = values.reduce((a, b) => a + b, 0);
  if (name === 'housed') return [name, values.includes(0) ? 0 : Math.max(...values)]; // the last of them
  if (name === 'first-died') { // 0 is for nobody
    const ticks = values.filter(tick => tick > 0);
    return [name, ticks.length === 0 ? 0 : Math.min(...ticks)];
  }
  return [name, name === 'worst-ms' ? Math.max(...values) : name === 'average-ms' ? sum / values.length : sum];
}));
const columns = seeds.length > 1 ? [...results, total] : results;
const heads = [...seeds.map(seed => `seed ${seed}`), ...seeds.length > 1 ? ['all'] : []];
const line = (name: string, values: readonly string[]) =>
  console.log(name.padEnd(42) + values.map((value, i) => value.padStart(Math.max(heads[i].length, 8) + 2)).join(''));
console.log();
line(`${people} people, ${minutes} minutes of play${ladders ? ', ladders' : ''}${beds ? ', beds' : ''}`, heads);
for (const row of ROWS) {
  if (row === undefined) console.log();
  else line(row[0], columns.map(row[1]));
}
console.log(`\n${BIG_CROWD.join(' ')}\n${run(['lab', ...BIG_CROWD])}`);
console.log(`Pictures of the world are in ${folder}, with what was dug in cream, what was built in purple, people in red and the chest in green.`);
