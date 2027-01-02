import './browser.ts';
import assert from 'node:assert/strict';
import { test } from 'node:test';
import type { Person, Role } from '../src/core.ts';
import { PeoplePanel } from '../src/people-panel.ts';
import { activityOf, pick, tally, toReach, type Change } from '../src/people.ts';

const person = (number: number, role: Role, doing: Person['doing'] = 'nothing', x = number, jobs = doing === 'nothing' ? 0 : 1): Person =>
  ({ number, doing, at: { x, y: 20 }, to: { x, y: 20 }, part: 0, lasts: 0, jobs, carrying: 0, tool: 'hands', role, needs: { tiredness: 0, hunger: 0 } });
const numbers = (people: readonly Person[]) => people.map(({ number }) => number);
const middle = { x: 0, y: 20 };
const crowd = [person(1, 'none'), person(2, 'miner', 'digging'), person(3, 'miner'), person(4, 'miner'), person(5, 'builder', 'moving'), person(6, 'miner', 'dead'), person(7, 'farmer', 'sleeping')];

function panel (people = crowd) {
  const root = document.createElement('div');
  document.body.replaceChildren(root);
  const changes: Change[] = [];
  const made = new PeoplePanel(root, change => { changes.push(change); }, () => middle);
  made.show(people);
  const press = (name: string, ctrlKey = false) => {
    const button = [...root.querySelectorAll('button')].find(each => (each.getAttribute('aria-label') ?? each.textContent) === name);
    assert.ok(button, name);
    button.dispatchEvent(new MouseEvent('click', { ctrlKey, bubbles: true }));
  };
  const type = (name: string, value: string) => {
    const input = root.querySelector<HTMLInputElement>(`input[aria-label="${name}"]`)!;
    input.value = value;
    input.dispatchEvent(new Event('change'));
    return input;
  };
  return { root, made, changes, press, type };
}

test('everyone alive is counted once, by role and what they are at', () => {
  const counts = tally(crowd);
  assert.deepEqual(counts.miner, { idle: 2, waiting: 0, working: 1, walking: 0, sleeping: 0, eating: 0 });
  assert.equal(Object.values(counts).flatMap(each => Object.values(each)).reduce((sum, count) => sum + count, 0), 6);
  assert.equal(activityOf(person(1, 'none', 'nothing', 0, 2)), 'waiting');
  assert.equal(activityOf(person(1, 'none', 'dead')), undefined);
});

test('those with nothing to do are picked first, and then the nearest', () => {
  assert.deepEqual(numbers(pick([person(1, 'miner', 'digging', 1), person(2, 'miner', 'nothing', 50), person(3, 'miner', 'nothing', -9), person(4, 'miner', 'moving', 3)], 3, middle)), [3, 2, 1]);
});

test('more of a role come from those with none, then from the others, and with fewer the rest have none', () => {
  assert.deepEqual(toReach(crowd, 'farmer', 4, middle), { people: [1, 3, 4], role: 'farmer' });
  assert.deepEqual(toReach(crowd, 'miner', 1, middle), { people: [3, 4], role: 'none' });
  assert.deepEqual(toReach(crowd, 'miner', 3, middle).people, []);
  assert.equal(toReach(crowd, 'builder', 99, middle).people.length, 5); // all there are
});

test('a number in the table chooses those people, and Ctrl adds more', () => {
  const { made, press, changes } = panel();
  press('Miners, idle');
  assert.deepEqual([...made.chosen], [3, 4]);
  press('Everyone sleeping', true);
  assert.deepEqual([...made.chosen], [3, 4, 7]);
  press('Miners');
  assert.deepEqual([...made.chosen], [2, 3, 4]);
  press('Farmer');
  assert.deepEqual(changes, [{ people: [2, 3, 4], role: 'farmer' }]);
  assert.equal(made.chosen.size, 0);
});

test('with only some changed, the rest stay chosen for something else', () => {
  const { made, press, type, changes } = panel();
  press('Everyone');
  assert.equal(made.chosen.size, 6);
  type('How many of them', '2');
  press('Builder');
  press('Farmer');
  assert.deepEqual(changes.map(({ people, role }) => [role, people.length]), [['builder', 2], ['farmer', 3]]); // one is a farmer
  assert.equal(made.chosen.size, 0);
});

test('a total that is typed over is reached, and nonsense is put back', () => {
  const { type, changes } = panel();
  type('Farmers', '3');
  assert.deepEqual(changes, [{ people: [1, 3], role: 'farmer' }]);
  assert.equal(type('Miners', '').value, '3');
  assert.equal(type('Miners', '-4').value, '3');
  assert.equal(changes.length, 1);
});

test('whoever dies is no longer chosen', () => {
  const { made, press } = panel();
  press('Miners');
  made.show(crowd.map(each => each.number === 3 ? person(3, 'miner', 'dead') : each));
  assert.deepEqual([...made.chosen], [2, 4]);
});
