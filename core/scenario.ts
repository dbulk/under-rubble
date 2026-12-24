// Plays a scenario saved from /core.html in the lab, and checks that it comes to the same hash
import { spawnSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { labOrder } from '../src/core.ts';
import { readScenario, type Scenario } from '../src/scenario.ts';

function fail (why: string): never {
  console.error(why);
  process.exit(1);
}

const [file] = process.argv.slice(2);
if (file === undefined) fail('usage: npm run scenario -- <file>');

let scenario: Scenario;
try {
  scenario = readScenario(readFileSync(resolve(process.env.INIT_CWD ?? '.', file), 'utf8')); // npm moves to the repo's folder
} catch (error) {
  fail(`${file}: ${(error as Error).message}`);
}
const { seed, ticks, hash, orders } = scenario;
const { status, stdout } = spawnSync(fileURLToPath(new URL('run', import.meta.url)), ['lab', 'run', seed, String(ticks), '-'], {
  input: orders.map(order => `${labOrder(order)}\n`).join(''),
  encoding: 'utf8',
  stdio: ['pipe', 'pipe', 'inherit']
});
if (status !== 0) fail('The lab could not play it.');
const came = stdout.trim().split(' ').pop();
if (hash !== undefined && came !== hash) fail(`It came to ${came} at tick ${ticks}, and not ${hash} as when it was saved.`);
console.log(`${came} at tick ${ticks}${hash === undefined ? '' : ', the same as when it was saved'}`);
