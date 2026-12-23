import assert from 'node:assert/strict';
import { beforeEach, test } from 'node:test';
import './browser.ts';

const { StartScreen, choose } = await import('../src/start.ts'); // once there's a browser for it

let log: string[] = [];

function open (saved: boolean): { screen: InstanceType<typeof StartScreen>, click: (label: string) => void, labels: () => string[] } {
  const screen = new StartScreen({
    name: 'Test',
    choices: choose('Level', [['easy', 'Easy'], ['hard', 'Hard']], 'easy', (level) => { log.push(level); }),
    onPlay: () => { log.push('play'); },
    onResume: () => { log.push('resume'); },
    pages: { Credits: () => ['Made by us'] }
  });
  document.body.replaceChildren(screen.element);
  screen.show(saved);
  const buttons = (): HTMLButtonElement[] => [...screen.element.querySelectorAll('button')];
  return {
    screen,
    click: (label) => { buttons().find(({ textContent }) => textContent === label)?.click(); },
    labels: () => buttons().map(({ textContent }) => textContent)
  };
}

beforeEach(() => { log = []; });

test('choosing only chooses, and Play starts', () => {
  const { click } = open(false);
  click('Hard');
  assert.deepEqual(log, ['hard']);
  click('Play');
  assert.deepEqual(log, ['hard', 'play']);
});

test('a saved game is resumed, and is still there after New Game until Play', () => {
  const { screen, click, labels } = open(true);
  assert.deepEqual(labels(), ['Resume', 'New Game', 'Credits']);
  click('New Game');
  assert.deepEqual(labels(), ['Play', 'Easy', 'Hard', 'Back', 'Credits']);
  assert.deepEqual(log, []);
  click('Back');
  click('Resume');
  assert.deepEqual(log, ['resume']);
  click('New Game');
  assert.equal(screen.back(), true);
  assert.equal(screen.back(), false);
  assert.deepEqual(labels(), ['Resume', 'New Game', 'Credits']);
  click('New Game');
  click('Play');
  assert.deepEqual(log, ['resume', 'play']);
});
