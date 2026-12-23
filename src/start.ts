import { el } from './dom.ts';

export type Content = Array<string | HTMLElement>;

/** What moves behind the start screen */
export interface Backdrop {
  readonly element: HTMLElement
  /** Called with the element on the page. It may be running already. */
  start: () => void
  stop: () => void
}

interface Options {
  readonly name: string
  /** Markup to show instead of the name */
  readonly logo?: string
  readonly backdrop?: Backdrop
  /** What to choose before a new game, such as a level. It goes under Play, so it can't move it. */
  readonly choices?: HTMLElement
  /** Starts a new game */
  readonly onPlay: () => void
  /** Carries on with the saved game. Needed only in a game that saves. */
  readonly onResume?: () => void
  /** What opens inside the screen, by the label of its button. Made each time it's opened. */
  readonly pages: Readonly<Record<string, () => Content>>
}

/** Texts become paragraphs */
export const parts = (content: Content): HTMLElement[] =>
  content.map((part) => typeof part === 'string' ? el('p', {}, part) : part);

/** What a game opens on. It fills the game's box, with Play always in the same place. */
export class StartScreen {
  readonly element = el('div', { className: 'start' });
  private readonly backdrop: Backdrop | undefined;
  private readonly choices: HTMLElement | undefined;
  private readonly main: HTMLElement;
  private readonly play: HTMLButtonElement;
  private readonly under = el('div', { className: 'under' });
  private readonly newGame = makeButton('New Game', () => { this.offer(false); this.play.focus(); });
  private readonly keep = makeButton('Back', () => { this.back(); });
  private saved = false; // whether there's a game to resume
  private resuming = false; // whether Play would resume it
  private opened: { page: HTMLElement, back: HTMLButtonElement, from: HTMLButtonElement } | undefined;

  constructor ({ name, logo, backdrop, choices, onPlay, onResume, pages }: Options) {
    this.backdrop = backdrop;
    this.choices = choices;
    this.play = makeButton('Play', () => { (this.resuming ? onResume : onPlay)?.(); }, 'play');
    const title = el('h1', { ariaLabel: name });
    if (logo === undefined) {
      title.textContent = name;
    } else {
      title.innerHTML = logo;
    }
    const links = Object.entries(pages).map(([label, content]) => {
      const link = makeButton(label, () => { this.open(label, content(), link); });
      return link;
    });
    this.main = el('div', { className: 'main' },
      el('div', { className: 'top' }, title, el('p', {}, 'by Dave Bulkin')),
      this.play,
      this.under,
      el('div', { className: 'links' }, ...links));
    this.element.append(...backdrop === undefined ? [] : [backdrop.element], this.main);
    this.offer(false);
  }

  get shown (): boolean {
    return !this.element.hidden;
  }

  /** With a saved game, Play turns into Resume, and New Game goes under it */
  show (saved = false): void {
    this.saved = saved;
    this.offer(saved);
    this.element.hidden = false;
    this.backdrop?.start();
  }

  hide (): void {
    if (this.shown) {
      // Or the hidden button would still get keys until the next frame
      this.element.querySelector<HTMLElement>(':focus')?.blur();
      this.element.hidden = true;
      this.stop();
    }
  }

  /** Stops what moves, such as when the game leaves the page */
  stop (): void {
    this.backdrop?.stop();
  }

  focus (): void {
    (this.opened?.back ?? this.play).focus();
  }

  /** Closes what's open inside the screen, or goes back to the saved game. Returns whether there was anything to do. */
  back (): boolean {
    if (this.opened !== undefined) {
      const { page, from } = this.opened;
      this.opened = undefined;
      page.remove();
      this.main.inert = false;
      from.focus();
      return true;
    }
    if (this.saved && !this.resuming) {
      this.offer(true);
      this.newGame.focus();
      return true;
    }
    return false;
  }

  private offer (resume: boolean): void {
    this.resuming = resume;
    this.play.textContent = resume ? 'Resume' : 'Play';
    this.under.replaceChildren(...resume
      ? [this.newGame]
      : [...this.choices === undefined ? [] : [this.choices], ...this.saved ? [this.keep] : []]);
  }

  private open (label: string, content: Content, from: HTMLButtonElement): void {
    const back = makeButton('Back', () => { this.back(); });
    const page = el('section', { className: 'sub', ariaLabel: label }, el('h2', {}, label), ...parts(content), back);
    this.opened = { page, back, from };
    this.main.inert = true;
    this.element.append(page);
    back.focus({ preventScroll: true }); // it's under a long table, which is read from the top
  }
}

/** Buttons for one choice out of a few, for under Play */
export function choose<T extends string> (label: string, options: ReadonlyArray<readonly [value: T, name: string]>, chosen: T, onChoose: (value: T) => void): HTMLElement {
  const buttons = options.map(([value, name]) => {
    const button = makeButton(name, () => {
      buttons.forEach((other) => { other.ariaPressed = String(other === button); });
      onChoose(value);
    });
    button.ariaPressed = String(value === chosen);
    return button;
  });
  return el('div', { className: 'choices', role: 'group', ariaLabel: label }, ...buttons);
}

function makeButton (label: string, onClick: () => void, className = ''): HTMLButtonElement {
  const button = el('button', { type: 'button', className }, label);
  button.addEventListener('click', onClick);
  return button;
}
