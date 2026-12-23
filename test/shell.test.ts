import assert from 'node:assert/strict';
import { beforeEach, test } from 'node:test';
import { audioState, look, press, settle, wait } from './browser.ts';
import type { Scores, Tables } from '../src/scores.ts';
import { Shell, type Content } from '../src/shell.ts';

/** The least a game can be */
class TestGame extends Shell {
  readonly calls: string[] = [];
  readonly keys: string[] = [];
  constructor () { super('Test'); }
  now (): string { return this.state; }
  end (score: number): void { this.finish(score, `You got ${score}`); }
  level (): void { this.interrupt('Level 2', ['Well done'], 'Start'); }
  protected newGame (): void { this.calls.push('new'); }
  protected setPlaying (playing: boolean): void { this.calls.push(playing ? 'go' : 'stop'); }
  protected helpContent (): Content { return ['Press things']; }
  protected creditsContent (): Content { return ['Made by us']; }
  protected pauseContent (): Content { return ['Still here']; }
  protected formatScore (score: number): string { return `${score} points`; }
  protected keyDown ({ key }: KeyboardEvent): void { this.keys.push(key); }
}
customElements.define('test-game', TestGame);

function place (): TestGame {
  const game = new TestGame();
  document.body.append(game);
  wait(1); // until its dialog can be closed
  return game;
}

function playing (): TestGame {
  const game = place();
  look(game).click('Play');
  return game;
}

/** Keeps public scores, with nobody on them */
function host (): Scores & { calls: string[] } {
  const calls: string[] = [];
  const empty: Tables = { week: [], all: [] };
  return {
    calls,
    start () { calls.push('start'); },
    async top () { return empty; },
    async submit (_board, initials, score) {
      calls.push(`${initials} ${score}`);
      return { week: [], all: [{ initials, score }] };
    }
  };
}

beforeEach(() => {
  document.body.replaceChildren();
  localStorage.clear();
});

test('it opens on its start screen, and Play plays', () => {
  const game = place();
  assert.equal(game.now(), 'title');
  assert.equal(look(game).title, 'Test');
  look(game).click('Play');
  assert.equal(game.now(), 'playing');
  assert.equal(look(game).title, '');
  assert.deepEqual(game.calls, ['stop', 'go']);
});

test('a dialog can not be closed in its first moment', () => {
  const game = playing();
  press('Escape');
  look(game).click('Resume');
  press('Escape');
  assert.equal(game.now(), 'paused');
  wait(0.5);
  press('Escape');
  assert.equal(game.now(), 'playing');
});

test('Escape, the button and hiding the page all pause it, and the same game goes on', () => {
  const game = playing();
  for (const pause of [
    () => { press('Escape'); },
    () => { look(game).click('Pause'); },
    () => { document.dispatchEvent(new Event('visibilitychange')); }
  ]) {
    pause();
    assert.equal(game.now(), 'paused');
    assert.equal(look(game).title, 'Paused');
    wait(1);
    look(game).click('Resume');
    assert.equal(game.now(), 'playing');
  }
  assert.ok(!game.calls.includes('new'));
});

test('only a game being played can be paused', () => {
  const game = place();
  document.dispatchEvent(new Event('visibilitychange'));
  assert.equal(look(game).title, 'Test');
  look(game).click('Play');
  game.end(5);
  document.dispatchEvent(new Event('visibilitychange'));
  assert.equal(game.now(), 'over');
  assert.equal(look(game).title, 'You got 5');
});

test('a game can stop between levels', () => {
  const game = playing();
  game.level();
  assert.equal(game.now(), 'paused');
  assert.match(look(game).text, /Well done/);
  wait(1);
  look(game).click('Start');
  assert.equal(game.now(), 'playing');
  assert.ok(!game.calls.includes('new'));
});

test('it gets keys only while it is played, and only its own', () => {
  const game = place();
  press('a');
  look(game).click('Play');
  press('b');
  const field = document.createElement('input');
  document.body.append(field);
  press('c', 'c', field);
  press('Escape', 'Escape', field);
  window.dispatchEvent(new KeyboardEvent('keydown', { key: 'd', ctrlKey: true }));
  assert.deepEqual(game.keys, ['b']);
  assert.equal(game.now(), 'playing');
});

test('the end shows how it went against the best before it, and then a new game starts', () => {
  const game = playing();
  game.end(50);
  assert.equal(game.now(), 'over');
  assert.match(look(game).text, /Your best yet!/);
  wait(1);
  look(game).click('Play Again');
  assert.equal(game.now(), 'playing');
  assert.deepEqual(game.calls, ['stop', 'go', 'stop', 'new', 'go']);
  game.end(20);
  assert.match(look(game).text, /Your best is 50 points\./);
});

test('its pages open inside the start screen, and Back or Escape closes them', () => {
  const game = place();
  for (const [page, text, close] of [
    ['How to Play', /Press things/, () => { look(game).click('Back'); }],
    ['Credits', /Made by us/, () => { press('Escape'); }]
  ] as const) {
    look(game).click(page);
    assert.equal(look(game).title, page);
    assert.match(look(game).text, text);
    close();
    assert.equal(look(game).title, 'Test');
    assert.equal(game.shadowRoot?.activeElement?.textContent, page);
  }
  press('Escape');
  assert.equal(game.now(), 'title');
  assert.deepEqual(game.calls, ['stop']);
});

test('high scores open from the start screen', async () => {
  const game = playing();
  game.end(70);
  game.remove();

  const another = place();
  another.scores = host();
  look(another).click('High Scores');
  await settle();
  assert.equal(another.now(), 'title');
  assert.match(look(another).text, /All time.*This week.*Mine/);
  wait(1);
  look(another).click('Mine');
  assert.match(look(another).text, /70 points/);
  look(another).click('Back');
  look(another).click('Play');
  assert.equal(another.now(), 'playing');
});

test('the page hears of each new game, but not of a pause', () => {
  const game = place();
  const scores = host();
  game.scores = scores;
  look(game).click('Play');
  press('Escape');
  wait(1);
  press('Escape');
  assert.deepEqual(scores.calls, ['start']);
  game.end(0);
  wait(1);
  press('Escape');
  assert.deepEqual(scores.calls, ['start', 'start']);
});

test('Escape does nothing while it asks for initials, and works again after', async () => {
  const game = place();
  const scores = host();
  game.scores = scores;
  look(game).click('Play');
  game.end(30);
  await settle();
  wait(1);
  press('Escape');
  assert.equal(game.now(), 'over');

  const form = game.shadowRoot?.querySelector('form') as HTMLFormElement;
  (form.querySelector('input') as HTMLInputElement).value = 'ABC';
  form.dispatchEvent(new Event('submit', { cancelable: true }));
  await settle();
  assert.deepEqual(scores.calls, ['start', 'ABC 30']);
  press('Escape');
  assert.equal(game.now(), 'playing');
});

test('initials can be skipped with the button', async () => {
  const game = place();
  game.scores = host();
  look(game).click('Play');
  game.end(30);
  await settle();
  wait(1);
  look(game).click('Play Again');
  assert.equal(game.now(), 'playing');
});

test('taken off the page it pauses, lets go of the audio and hears nothing', () => {
  const game = playing();
  assert.equal(audioState(), 'running');
  game.remove();
  assert.equal(game.now(), 'paused');
  assert.equal(audioState(), 'closed');
  wait(1);
  press('Escape');
  assert.equal(game.now(), 'paused');
});

test('put back on the page it is where it was', () => {
  const game = playing();
  game.remove();
  document.body.append(game);
  assert.equal(look(game).title, 'Paused');
  wait(1);
  press('Escape');
  assert.equal(game.now(), 'playing');
  press('x');
  assert.deepEqual(game.keys, ['x']); // once, not once for each time it was added
  game.end(5);
  game.remove();
  document.body.append(game);
  assert.equal(look(game).title, 'You got 5');
  assert.ok(!game.calls.includes('new'));
});

test('a page that sets the volume replaces the sound button', () => {
  const game = place();
  const button = [...game.shadowRoot?.querySelectorAll('button') ?? []].find(({ textContent }) => textContent === 'Sound: On');
  assert.equal(button?.hidden, false);
  game.setAttribute('effects-volume', '0.5');
  assert.equal(button?.hidden, true);
  game.removeAttribute('effects-volume');
  assert.equal(button?.hidden, false);
});
