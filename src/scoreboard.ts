import { el } from './dom.ts';
import { makesTable, placeOf, type Entry, type MyScore, type Scores, type Tables } from './scores.ts';
import { load, save } from './storage.ts';

const TABS = { all: 'All time', week: 'This week', mine: 'Mine' } as const;
type Tab = keyof typeof TABS;

interface Options {
  readonly mine: readonly MyScore[]
  /** The place in mine of the game that just ended, or -1 */
  readonly place: number
  /** How a score is written */
  readonly format: (score: number) => string
  /** Which of the service's boards */
  readonly board: string
}

const formatDate = (at: number): string =>
  at === 0 ? 'Earlier' : new Date(at).toLocaleDateString(undefined, { day: 'numeric', month: 'short', year: 'numeric' });

/** Shows the player's own scores, everyone's if there's a service for them, and asks for initials */
export class Scoreboard {
  readonly element = el('div', { className: 'scores' });
  private readonly options: Options;
  private readonly note = el('p', { role: 'status', hidden: true });
  private readonly tabs = el('div', { className: 'tabs', hidden: true });
  private readonly list = el('ol');
  private readonly places: Record<Tab, number>;
  private tables: Tables = { week: [], all: [] };

  constructor (options: Options) {
    this.options = options;
    this.places = { all: -1, week: -1, mine: options.place };
    this.element.append(this.note, this.tabs, this.list);
    this.show('mine');
  }

  /** Gets everyone's scores. With a score of its own to add, asks for initials if it makes a table. */
  async connect (scores: Scores, score = 0): Promise<void> {
    try {
      this.tables = await scores.top(this.options.board);
    } catch {
      this.say('Public scores can’t be reached right now.');
      return;
    }
    this.tabs.hidden = false;
    if (makesTable(this.tables, score)) {
      this.ask(scores, score);
    } else {
      this.show(score > 0 ? 'mine' : 'all');
    }
  }

  private ask (scores: Scores, score: number): void {
    const saved = load('initials');
    const input = el('input', {
      value: typeof saved === 'string' ? saved : '',
      maxLength: 3,
      autocomplete: 'off',
      autocapitalize: 'characters',
      spellcheck: false,
      ariaLabel: 'Your three initials'
    });
    const enter = el('button', { className: 'primary' }, 'Enter');
    const form = el('form', {}, el('label', { className: 'slots' }, input), enter);
    const check = (): void => {
      input.value = input.value.toUpperCase().replace(/[^A-Z]/g, '');
      enter.disabled = input.value.length !== 3;
    };
    input.addEventListener('input', check);
    form.addEventListener('submit', (event) => {
      event.preventDefault();
      const entry = { initials: input.value, score };
      enter.disabled = true;
      input.readOnly = true;
      scores.submit(this.options.board, entry.initials, score).then((tables) => {
        save('initials', entry.initials);
        form.remove();
        this.note.hidden = true;
        this.showAdded(tables, entry);
      }, (error: unknown) => {
        if (error instanceof Error && error.name === 'InitialsError') {
          this.say('Not those ones. Try others.');
          input.readOnly = false;
          input.select();
        } else {
          form.remove();
          this.say('That couldn’t be added to the public scores. It’s still in yours.');
          this.show('mine');
        }
      });
    });
    check();
    this.say('You made the high scores! Enter your initials.');
    this.note.after(form);
    // Focus would bring up the keyboard on a phone, over the rest
    if (matchMedia('(pointer: fine)').matches) {
      input.select();
    }
  }

  private showAdded (tables: Tables, entry: Entry): void {
    this.tables = tables;
    this.places.all = placeOf(tables.all, entry);
    this.places.week = placeOf(tables.week, entry);
    this.show(this.places.all >= 0 ? 'all' : this.places.week >= 0 ? 'week' : 'mine');
  }

  private say (text: string): void {
    this.note.textContent = text;
    this.note.hidden = false;
  }

  private show (tab: Tab): void {
    const { mine, format } = this.options;
    if (this.tabs.childElementCount === 0) {
      this.tabs.append(...(Object.keys(TABS) as Tab[]).map((key) => {
        const button = el('button', { type: 'button' }, TABS[key]);
        button.dataset.tab = key;
        button.addEventListener('click', () => { this.show(key); });
        return button;
      }));
    }
    for (const button of this.tabs.querySelectorAll('button')) {
      button.ariaPressed = String(button.dataset.tab === tab);
    }
    const rows = tab === 'mine'
      ? mine.map(({ score, at }) => [formatDate(at), score] as const)
      : this.tables[tab].map(({ initials, score }) => [initials, score] as const);
    this.list.ariaLabel = TABS[tab];
    this.list.replaceChildren(...rows.map(([who, score], i) =>
      el('li', { className: i === this.places[tab] ? 'new' : '' }, el('span', {}, who), el('b', {}, format(score)))));
    if (rows.length === 0) {
      this.list.append(el('li', { className: 'none' }, 'None yet'));
    }
  }
}
