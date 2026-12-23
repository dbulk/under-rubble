import { el } from './dom.ts';
import { Scoreboard } from './scoreboard.ts';
import { MyScores, type Scores } from './scores.ts';
import { Sound } from './sound.ts';
import { StartScreen, parts, type Backdrop, type Content } from './start.ts';
import styles from './styles.ts';

const BOARD = 'main'; // the only one
const DIALOG_DELAY = 400; // ms before it can be closed, as a click or key may have been meant for the game

/** The start screen shows in title. A stop between levels is a pause too. A dialog is open in paused and over. */
export type State = 'title' | 'playing' | 'paused' | 'over';

export type { Content };

interface Dialog {
  readonly title: string
  readonly content: Content
  /** On the button that closes it */
  readonly action: string
  /** What happens once it's closed, by its button or the Escape key */
  readonly onClose: () => void
  /** Whether Escape closes it at the moment. It always does if this is left out. */
  readonly canEscape?: () => boolean
}

/** Everything around the rules that isn't about one game: starting, pausing and ending, dialogs, volume and scores */
export abstract class Shell extends HTMLElement {
  static readonly observedAttributes = ['effects-volume'];
  /** The sounds a page around the game can set the volume of, each with an attribute such as effects-volume */
  readonly channels = ['effects'] as const;

  /** Set by a page that keeps public scores. Without it, there are only the player's own. */
  scores: Scores | undefined = undefined;

  protected state: State = 'title';
  protected readonly mine = new MyScores();
  protected readonly sound = new Sound();
  /** Starts with the header. The game adds the rest. */
  protected readonly page: HTMLElement;
  /** Markup for the start screen to show instead of the game's name */
  protected readonly logo: string | undefined = undefined;
  protected readonly backdrop: Backdrop | undefined = undefined;
  private start: StartScreen | undefined; // made when the game is first on a page
  private readonly heading: string;
  private readonly soundButton = this.button('', () => { this.sound.toggle(); this.showSound(); });
  private readonly pauseButton = this.button('Pause', () => { this.pause(); });
  private readonly dialog = el('dialog');
  private shown: Dialog | undefined; // in the dialog
  private shownAt = 0;
  private connection = new AbortController(); // ends when the game leaves the page

  constructor (title: string) {
    super();
    this.heading = title;
    this.page = el('div', { className: 'page' }, el('header', {}, el('h1', {}, title), this.soundButton, this.pauseButton));
    this.attachShadow({ mode: 'open' }).append(el('style', {}, styles), this.page, this.dialog);
    this.showSound();
  }

  /** Replaces the one that's over */
  protected abstract newGame (): void;
  /** Called with every change of state. Whatever moves should do so only while it's playing. */
  protected abstract setPlaying (playing: boolean): void;
  protected abstract helpContent (): Content;
  protected abstract creditsContent (): Content;
  protected abstract pauseContent (): Content;
  protected abstract formatScore (score: number): string;
  /** Adds what the game listens to outside itself, with the signal, which removes it when the game leaves the page */
  protected listen? (signal: AbortSignal): void;
  /** Called with keys meant for the game, while it's playing. Escape pauses without it. */
  protected keyDown? (event: KeyboardEvent): void;

  connectedCallback (): void {
    this.connection = new AbortController();
    const { signal } = this.connection;
    window.addEventListener('keydown', this.onKeyDown, { signal });
    document.addEventListener('visibilitychange', this.pause, { signal });
    this.listen?.(signal);
    if (this.dialog.open) { // it's back, and carries on from where it was
      this.focusAction();
    } else {
      this.start ??= this.makeStart();
      this.enter('title');
      this.start.focus();
    }
  }

  disconnectedCallback (): void {
    this.pause();
    this.start?.stop();
    this.connection.abort();
    this.sound.close();
  }

  /** A page that sets effects-volume, from 0 to 1, takes over from the game's own sound button */
  attributeChangedCallback (_name: string, _old: string | null, value: string | null): void {
    const volume = value === null ? NaN : Number(value);
    this.sound.hostVolume = Number.isFinite(volume) ? Math.min(1, Math.max(0, volume)) : undefined;
    this.soundButton.hidden = this.sound.hostVolume !== undefined;
  }

  protected button (label: string, onClick: () => void, className = ''): HTMLButtonElement {
    const button = el('button', { type: 'button', className }, label);
    button.addEventListener('click', onClick);
    return button;
  }

  protected readonly pause = (): void => {
    if (this.state === 'playing') {
      this.interrupt('Paused', this.pauseContent(), 'Resume');
    }
  };

  /** Pauses with a message of the game's own, such as between levels */
  protected interrupt (title: string, content: Content, action: string): void {
    this.enter('paused');
    this.showDialog({ title, content, action, onClose: () => { this.play(); } });
  }

  /** Ends the game and shows how it went. The note goes before the player's best. */
  protected finish (score: number, title: string, note = ''): void {
    this.enter('over');
    this.mine.refresh();
    const { best } = this.mine;
    const board = this.scoreboard(this.mine.add(score, Date.now()));
    this.showDialog({
      title,
      content: [note + (score > best ? 'Your best yet!' : `Your best is ${this.formatScore(best)}.`), board.element],
      action: 'Play Again',
      onClose: () => { this.play(); },
      // Not while it asks for initials, as that would lose the public score. The button still skips them.
      canEscape: () => board.element.querySelector('form') === null
    });
    if (this.scores !== undefined) {
      void board.connect(this.scores, score);
    }
  }

  /** Whether the dialog has been open for long enough that a click is meant for it */
  protected get dialogReady (): boolean {
    return performance.now() - this.shownAt > DIALOG_DELAY;
  }

  private play (): void {
    if (this.state === 'over') {
      this.newGame();
    }
    if (this.state !== 'paused') {
      this.mine.refresh(); // a game may show the best during play
      this.scores?.start();
    }
    // Focus is on Play, or on the button that opened the dialog, where Space would press it instead of playing
    (this.shadowRoot?.activeElement as HTMLElement | null)?.blur();
    this.sound.unlock();
    this.enter('playing');
  }

  private enter (state: State): void {
    this.state = state;
    const playing = state === 'playing';
    this.page.hidden = state === 'title'; // or it could make the start screen scroll
    this.page.inert = !playing;
    this.page.classList.toggle('playing', playing);
    this.pauseButton.disabled = !playing;
    if (state === 'title') {
      this.start?.show();
    } else {
      this.start?.hide();
    }
    this.setPlaying(playing);
  }

  /** Keys typed into the page around the game, such as on its controls, are left alone */
  private ownsKey ({ target }: KeyboardEvent): boolean {
    return target === this || target === document.body || target === document.documentElement;
  }

  private readonly onKeyDown = (event: KeyboardEvent): void => {
    if (!this.ownsKey(event)) {
      return;
    }
    if (this.state === 'title') {
      if (event.key === 'Escape' && this.start?.back() === true) {
        event.preventDefault();
      }
    } else if (this.state !== 'playing') {
      if (event.key === 'Escape') {
        event.preventDefault();
        if (this.shown?.canEscape?.() !== false) {
          this.closeDialog();
        }
      }
    } else if (event.ctrlKey || event.metaKey || event.altKey) {
      return;
    } else if (event.key === 'Escape') {
      event.preventDefault();
      this.pause();
    } else {
      this.keyDown?.(event);
    }
  };

  private makeStart (): StartScreen {
    const start = new StartScreen({
      name: this.heading,
      logo: this.logo,
      backdrop: this.backdrop,
      onPlay: () => { this.play(); },
      pages: {
        'High Scores': () => [this.openScores()],
        'How to Play': () => this.helpContent(),
        Credits: () => this.creditsContent()
      }
    });
    this.shadowRoot?.append(start.element);
    return start;
  }

  private openScores (): HTMLElement {
    this.mine.refresh();
    const board = this.scoreboard(-1);
    if (this.scores !== undefined) {
      void board.connect(this.scores);
    }
    return board.element;
  }

  private scoreboard (place: number): Scoreboard {
    return new Scoreboard({ mine: this.mine.entries, place, format: (score) => this.formatScore(score), board: BOARD });
  }

  private showDialog (dialog: Dialog): void {
    const { title, content, action } = dialog;
    this.shown = dialog;
    this.shownAt = performance.now();
    this.dialog.ariaLabel = title;
    this.dialog.replaceChildren(
      el('h2', {}, title),
      ...parts(content),
      this.button(action, () => { this.closeDialog(); }, 'primary')
    );
    // Not modal, which would shut off the whole page around the game as well
    this.dialog.show();
    this.focusAction();
  }

  private closeDialog (): void {
    if (this.dialogReady) {
      this.dialog.close();
      this.shown?.onClose();
    }
  }

  /** Not the first button in the dialog, such as a tab of the scores */
  private focusAction (): void {
    this.dialog.querySelector<HTMLElement>(':scope > .primary')?.focus();
  }

  private showSound (): void {
    this.soundButton.textContent = this.sound.muted ? 'Sound: Off' : 'Sound: On';
  }
}
