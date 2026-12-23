import assert from 'node:assert/strict';
import { beforeEach, test } from 'node:test';
import { audioState, look, press, settle, wait } from './browser.ts';
import { Shell, type Content } from '../src/shell.ts';

/** The least a game can be */
class TestGame extends Shell {
  readonly calls: string[] = [];
  readonly keys: string[] = [];
  constructor () { super('Test'); }
  now (): string { return this.state; }
  level (): void { this.interrupt('Level 2', ['Well done'], 'Start'); }
  protected newGame (): void { this.calls.push('new'); }
  protected setPlaying (playing: boolean): void { this.calls.push(playing ? 'go' : 'stop'); }
  protected helpContent (): Content { return ['Press things']; }
  protected creditsContent (): Content { return ['Made by us']; }
  protected pauseContent (): Content { return ['Still here']; }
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
  assert.deepEqual(game.calls, ['stop', 'new', 'go']);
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
  assert.equal(game.calls.filter((call) => call === 'new').length, 1);
});

test('only a game being played can be paused', () => {
  const game = place();
  document.dispatchEvent(new Event('visibilitychange'));
  assert.equal(game.now(), 'title');
  assert.equal(look(game).title, 'Test');
});

test('a game can stop between levels', () => {
  const game = playing();
  game.level();
  assert.equal(game.now(), 'paused');
  assert.match(look(game).text, /Well done/);
  wait(1);
  look(game).click('Start');
  assert.equal(game.now(), 'playing');
  assert.equal(game.calls.filter((call) => call === 'new').length, 1);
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

/** A game that takes its time to find a save */
class SavingGame extends TestGame {
  found: (saved: boolean) => void = () => {};
  protected findSaved (): Promise<boolean> { return new Promise((resolve) => { this.found = resolve; }); }
}
customElements.define('saving-game', SavingGame);

test('a saved game is resumed, even when Play is pressed before it was found', async () => {
  for (const early of [false, true]) {
    const game = new SavingGame();
    document.body.replaceChildren(game);
    if (early) {
      look(game).click('Play');
      assert.equal(game.now(), 'title');
    }
    game.found(true);
    await settle();
    if (!early) {
      look(game).click('Resume');
    }
    assert.equal(game.now(), 'playing');
    assert.ok(!game.calls.includes('new'));
  }
});

test('New Game replaces the saved one only once Play is pressed', async () => {
  const game = new SavingGame();
  document.body.append(game);
  game.found(true);
  await settle();
  look(game).click('New Game');
  assert.ok(!game.calls.includes('new'));
  look(game).click('Play');
  assert.deepEqual(game.calls, ['stop', 'new', 'go']);
});
