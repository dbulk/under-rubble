import './browser.ts';
import assert from 'node:assert/strict';
import { test } from 'node:test';
import type { Job, Person, Plan } from '../src/core.ts';
import { MinerPanel } from '../src/miner-panel.ts';

const person: Person = { number: 1, doing: 'nothing', at: { x: 0, y: 20 }, to: { x: 0, y: 20 }, part: 0, lasts: 0, jobs: 0, carrying: 0, tool: 'hands', role: 'none', needs: { tiredness: 20, hunger: 10 } };
const about = (jobs: Job[]) => ({ number: 1, person, plan: { path: [], jobs, closest: undefined, tries: 0, waited: 0, sight: 12, slower: 0 } satisfies Plan, carried: { slots: 8, holds: 10, pickaxe: undefined, stacks: [] } });

test('jobs are listed in order, and a long list is cut short', () => {
  const root = document.createElement('div');
  const panel = new MinerPanel(root);
  panel.show(about([{ kind: 'dig', x: 9, y: 20 }, { kind: 'place', x: 1, y: 2, material: 'coal' }, { kind: 'clear', x: 3, y: 4, size: { wide: 12, tall: 5 } }]));
  assert.deepEqual([...root.querySelectorAll('ol li')].map(({ textContent }) => textContent), ['1dig9, 20', '2place coal1, 2', '3clear 12 by 53, 4']);
  panel.show(about(Array.from({ length: 50 }, (_, x) => ({ kind: 'dig', x, y: 1 }))));
  assert.equal(root.querySelectorAll('ol li').length, 12);
  assert.match(root.textContent!, /and 38 more$/);
});

test('nothing is made again while it stays the same, and someone missing is said to be', () => {
  const root = document.createElement('div');
  const panel = new MinerPanel(root);
  panel.show(about([]));
  const first = root.firstChild;
  panel.show(about([]));
  assert.equal(root.firstChild, first);
  panel.show({ number: 7, person: undefined, plan: undefined, carried: undefined });
  assert.equal(root.textContent, 'There\'s no miner 7');
});

test('someone at the chest for what isn\'t there is said to be waiting for it', () => {
  const root = document.createElement('div');
  new MinerPanel(root).show(about([{ kind: 'fetch', x: 0, y: 20, material: 'coal' }]));
  assert.equal(root.querySelector('.doing')!.textContent, 'Waiting for coal');
});
