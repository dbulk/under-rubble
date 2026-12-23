import { el, reducedMotion } from './dom.ts';
import { COUNT, Game } from './game.ts';
import { seeded } from './random.ts';
import { Shell, type Content } from './shell.ts';

const formatTime = (seconds: number): string => `${seconds.toFixed(1)} s`;

class GameElement extends Shell {
  private game = new Game(seeded(Date.now()));
  private request = 0; // the next frame, while it's playing
  private lastFrame = 0;
  private readonly time = el('p', { className: 'time' });
  private readonly board = el('div', { className: 'board' });

  constructor () {
    super('Game Template');
    this.page.append(this.time, this.board);
    this.drawBoard();
  }

  protected newGame (): void {
    this.game = new Game(seeded(Date.now()));
    this.drawBoard();
  }

  protected setPlaying (playing: boolean): void {
    this.board.classList.toggle('covered', !playing); // no planning ahead while the clock is stopped
    cancelAnimationFrame(this.request);
    if (playing) {
      this.lastFrame = performance.now();
      this.request = requestAnimationFrame(this.frame);
    }
  }

  protected helpContent (): Content {
    return [`Tap 1 to ${COUNT} in order, as fast as you can.`];
  }

  protected creditsContent (): Content {
    return ['Made by Dave Bulkin\nCode under the MIT license'];
  }

  protected pauseContent (): Content {
    return [];
  }

  protected formatScore (score: number): string {
    return score.toLocaleString();
  }

  private drawBoard (): void {
    this.board.replaceChildren(...this.game.numbers.map((number) => {
      const button = this.button(String(number), () => { this.tap(number, button); });
      return button;
    }));
    this.showTime();
  }

  private readonly frame = (now: number): void => {
    this.game.step(Math.max(0, now - this.lastFrame) / 1000);
    this.lastFrame = now;
    this.showTime();
    this.request = requestAnimationFrame(this.frame);
  };

  private tap (number: number, button: HTMLButtonElement): void {
    this.sound.unlock();
    const event = this.game.tap(number);
    if (event === null) {
      return;
    }
    this.sound.play(event);
    if (event === 'wrong') {
      if (!reducedMotion()) {
        button.animate({ translate: ['0', '-6px', '6px', '0'] }, 150);
      }
      return;
    }
    button.ariaDisabled = 'true';
    if (event === 'won') {
      const { score, time } = this.game;
      this.finish(score, `You scored ${this.formatScore(score)}`, `In ${formatTime(time)}. `);
    }
  }

  private showTime (): void {
    this.time.textContent = formatTime(this.game.time);
  }
}

customElements.define('template-game', GameElement);
