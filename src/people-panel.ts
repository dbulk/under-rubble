/** Shows everyone at once, by role and what they're at, to choose many of them and give them roles. For development
 * only, like the rest of core.html. */
import type { Person, Point, Role } from './core.ts';
import { ACTIVITIES, peopleIn, pick, tally, toReach, type Change, type Group } from './people.ts';

const ROWS: readonly (readonly [Role, name: string, one: string])[] = [['builder', 'Builders', 'Builder'], ['miner', 'Miners', 'Miner'], ['farmer', 'Farmers', 'Farmer'], ['none', 'No role', 'No role']];

export class PeoplePanel {
  /** Whose numbers are chosen, all of them alive */
  readonly chosen = new Set<number>();
  private people: readonly Person[] = [];
  private readonly cells: { readonly group: Group, readonly button: HTMLButtonElement }[] = [];
  private readonly totals: { readonly role: Exclude<Role, 'none'>, readonly input: HTMLInputElement }[] = [];
  private readonly count = make('output', '');
  private readonly some = document.createElement('input');
  private readonly buttons: HTMLButtonElement[] = [];

  /** `near` is where to take people from, when only some are wanted */
  constructor (root: HTMLElement, give: (change: Change) => void, near: () => Point) {
    const table = document.createElement('table');
    const head = table.createTHead().insertRow();
    head.append(make('th', ''), this.cell('th', { }, 'Everyone'), ...ACTIVITIES.map(activity => this.cell('th', { activity }, `Everyone ${activity}`)));
    for (const [i, name] of ['All', ...ACTIVITIES].entries()) head.cells[i + 1].prepend(make('span', name));
    const body = table.createTBody();
    for (const [role, name] of ROWS) {
      const row = body.insertRow();
      const title = make('th', '');
      title.append(this.button({ role }, `All ${name.toLowerCase()}`, name));
      row.append(title, role === 'none' ? this.cell('td', { role }, name) : this.total(role, name, give, near),
        ...ACTIVITIES.map(activity => this.cell('td', { role, activity }, `${name}, ${activity}`)));
    }

    const bar = make('div', '');
    bar.className = 'assign';
    Object.assign(this.some, { type: 'number', min: '1', step: '1', placeholder: 'all', title: 'How many of them to change: those with nothing to do first, then the nearest to the middle of the view' });
    this.some.setAttribute('aria-label', 'How many of them');
    bar.append(this.count, this.some, ...ROWS.map(([role,, one]) => this.action(one, () => { this.assign(role, give, near()); })), this.action('Clear', () => {
      this.chosen.clear();
      this.showChosen();
    }));
    root.append(table, bar);
    this.showChosen();
  }

  /** Everyone there is, the dead too */
  show (people: readonly Person[]): void {
    this.people = people;
    const counts = tally(people);
    for (const { group: { role, activity }, button } of this.cells) {
      let count = 0;
      for (const [each] of ROWS) {
        for (const at of ACTIVITIES) count += (role ?? each) === each && (activity ?? at) === at ? counts[each][at] : 0;
      }
      button.disabled = count === 0;
      say(button, count === 0 ? '–' : count.toLocaleString('en'));
    }
    for (const { role, input } of this.totals) {
      const count = String(peopleIn(people, { role }).length);
      if (document.activeElement !== input && input.value !== count) input.value = count; // or they're typing one
    }
    const alive = new Set(peopleIn(people, {}).map(({ number }) => number));
    for (const number of this.chosen) {
      if (!alive.has(number)) this.chosen.delete(number);
    }
    this.showChosen();
  }

  private assign (role: Role, give: (change: Change) => void, near: Point): void {
    const those = peopleIn(this.people, {}).filter(({ number }) => this.chosen.has(number));
    if (!this.some.checkValidity()) return;
    const wanted = this.some.value === '' ? undefined : this.some.valueAsNumber;
    const others = those.filter(person => person.role !== role);
    const changed = wanted === undefined ? others : pick(others, wanted, near);
    if (changed.length > 0) give({ people: changed.map(({ number }) => number), role });
    // The rest stay chosen, to be given something else
    for (const { number } of wanted === undefined ? those : changed) this.chosen.delete(number);
    this.some.value = '';
    this.showChosen();
  }

  private choose (group: Group, more: boolean): void {
    if (!more) this.chosen.clear();
    for (const { number } of peopleIn(this.people, group)) this.chosen.add(number);
    this.showChosen();
  }

  private showChosen (): void {
    say(this.count, this.chosen.size === 0 ? 'Click a number to choose them' : `${this.chosen.size.toLocaleString('en')} chosen`);
    for (const button of this.buttons) button.disabled = this.chosen.size === 0;
    this.some.disabled = this.chosen.size === 0;
  }

  private button (group: Group, about: string, text = ''): HTMLButtonElement {
    const button = document.createElement('button');
    button.type = 'button';
    button.textContent = text;
    button.title = `Choose: ${about.toLowerCase()}. With Ctrl, as well as those who are chosen`;
    button.addEventListener('click', ({ ctrlKey, metaKey }) => { this.choose(group, ctrlKey || metaKey); });
    return button;
  }

  private cell (tag: 'td' | 'th', group: Group, about: string): HTMLElement {
    const made = make(tag, '');
    const button = this.button(group, about);
    button.setAttribute('aria-label', about);
    this.cells.push({ group, button });
    made.append(button);
    return made;
  }

  private total (role: Exclude<Role, 'none'>, name: string, give: (change: Change) => void, near: () => Point): HTMLElement {
    const made = make('td', '');
    const input = document.createElement('input');
    Object.assign(input, { type: 'number', min: '0', step: '1', required: true, title: `How many ${name.toLowerCase()} there are to be. More come from those with no role first, and then from the other roles: those with nothing to do, then the nearest to the middle of the view.` });
    input.setAttribute('aria-label', name);
    const now = () => String(peopleIn(this.people, { role }).length);
    input.addEventListener('change', () => {
      if (input.checkValidity()) {
        const change = toReach(this.people, role, input.valueAsNumber, near());
        if (change.people.length > 0) give(change);
      } else {
        input.value = now();
      }
    });
    input.addEventListener('keydown', ({ key }) => {
      if (key === 'Escape') input.value = now();
      if (key === 'Escape' || key === 'Enter') input.blur(); // which also gives it, if it's different
    });
    input.addEventListener('blur', () => { setTimeout(() => { if (input.isConnected && this.people.length > 0) this.show(this.people); }); });
    this.totals.push({ role, input });
    made.append(input);
    return made;
  }

  private action (name: string, act: () => void): HTMLButtonElement {
    const button = document.createElement('button');
    button.type = 'button';
    button.textContent = name;
    button.addEventListener('click', act);
    this.buttons.push(button);
    return button;
  }
}

/** Only when it's different, so that a click isn't lost */
function say (element: HTMLElement, text: string): void {
  if (element.textContent !== text) element.textContent = text;
}

function make (tag: string, text: string): HTMLElement {
  const made = document.createElement(tag);
  made.textContent = text;
  return made;
}
