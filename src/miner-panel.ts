/** Shows what the chosen miner is doing beside the world. For development only, like the rest of core.html. */
import { carriedLines } from './carried.ts';
import type { Carried, Person, Plan } from './core.ts';
import { JOB_COLORS, summary } from './plan.ts';

const MOST_JOBS = 12; // listed

export interface About {
  readonly number: number
  readonly person: Person | undefined
  readonly plan: Plan | undefined
  readonly carried: Carried | undefined
}

export class MinerPanel {
  private readonly root: HTMLElement;
  private shown = '';

  constructor (root: HTMLElement) {
    this.root = root;
  }

  show ({ number, person, plan, carried }: About): void {
    const about = person && plan && { ...summary(person, plan), jobs: plan.jobs.slice(0, MOST_JOBS), count: plan.jobs.length };
    const bag = carried ? carriedLines(carried) : [];
    const now = JSON.stringify([number, about, bag]);
    if (now === this.shown) return; // so that it can be selected
    this.shown = now;
    if (!about) {
      this.root.replaceChildren(element('p', 'doing', `There's no miner ${number}`));
      return;
    }

    const facts = document.createElement('dl');
    for (const [name, value] of about.facts) facts.append(element('dt', '', name), element('dd', '', value));
    const jobs = document.createElement('ol');
    for (const [i, { kind, x, y, material, size }] of about.jobs.entries()) {
      const item = document.createElement('li');
      item.style.setProperty('--job', JOB_COLORS[kind]);
      item.append(element('span', 'number', String(i + 1)), element('span', '', `${kind}${material === undefined ? '' : ` ${material}`}${size === undefined ? '' : ` ${size.wide} by ${size.tall}`}`), element('span', 'place', `${x}, ${y}`));
      jobs.append(item);
    }
    const more = about.count - about.jobs.length;
    const things = document.createElement('ul');
    things.append(...bag.map(line => element('li', '', line)));
    this.root.replaceChildren(
      element('p', 'doing', about.doing),
      ...about.note === undefined ? [] : [element('p', 'note', about.note)],
      facts,
      element('h2', '', 'Bag'), things,
      element('h2', '', about.count === 0 ? 'No jobs' : `Jobs (${about.count})`), jobs,
      ...more > 0 ? [element('p', '', `and ${more} more`)] : []
    );
  }
}

function element (tag: string, className: string, text: string): HTMLElement {
  const made = document.createElement(tag);
  if (className) made.className = className;
  made.textContent = text;
  return made;
}
