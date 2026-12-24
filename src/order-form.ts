import { TILES, type Material, type Point } from './core.ts';

export type Part = 'person' | 'tile' | 'material';

/** An order without whose it is or when it's for */
export interface Wanted<Kind extends string> extends Point {
  readonly kind: Kind
  readonly material?: Material
}

const FURTHEST = 1e9; // tiles, well inside what the simulation's 32 bits hold

/**
 * A button for each kind of order, made from their definition. A kind that needs nothing more is given at once.
 * Any other is held, and given to each tile clicked in the world, or typed, until it's put down.
 */
export class OrderForm<Kind extends string> {
  private readonly kinds: Readonly<Record<Kind, readonly Part[]>>;
  private readonly give: (wanted: Wanted<Kind>) => void;
  private readonly buttons = new Map<Kind, HTMLButtonElement>();
  private readonly form = document.createElement('form');
  private readonly hint = document.createElement('p');
  private readonly x = tileInput();
  private readonly y = tileInput();
  private readonly tile = document.createElement('div');
  private readonly material = document.createElement('select');
  private readonly materialLabel = labelled('material', this.material);
  private held: Kind | undefined;

  constructor (root: HTMLElement, kinds: Readonly<Record<Kind, readonly Part[]>>, give: (wanted: Wanted<Kind>) => void) {
    this.kinds = kinds;
    this.give = give;

    const row = document.createElement('div');
    row.className = 'row';
    for (const kind of Object.keys(kinds) as Kind[]) {
      const button = document.createElement('button');
      button.type = 'button';
      button.textContent = kind;
      button.addEventListener('click', () => { this.press(kind); });
      this.buttons.set(kind, button);
      row.append(button);
    }

    for (const tile of TILES) {
      if (tile === 'air') continue;
      const option = document.createElement('option');
      option.textContent = tile; // and its value
      this.material.append(option);
    }
    this.tile.className = 'row';
    this.tile.append(labelled('x', this.x), labelled('y', this.y));
    const submit = document.createElement('button');
    submit.textContent = 'Give';
    this.form.append(this.hint, this.tile, this.materialLabel, submit);
    this.form.addEventListener('submit', event => {
      event.preventDefault();
      this.send({ x: Number(this.x.value), y: Number(this.y.value) });
    });
    root.append(row, this.form);
    this.hold(undefined);
  }

  /** Gives the order being held to a tile clicked in the world. False if there's none, or it doesn't take a tile. */
  click ({ x, y }: Point): boolean {
    if (this.held === undefined || !this.kinds[this.held].includes('tile')) return false;
    this.x.value = String(x);
    this.y.value = String(y);
    this.send({ x, y });
    return true;
  }

  /** False if nothing was being held */
  putDown (): boolean {
    const had = this.held !== undefined;
    this.hold(undefined);
    return had;
  }

  private press (kind: Kind): void {
    if (this.held === kind) {
      this.hold(undefined);
    } else if (this.kinds[kind].some(part => part !== 'person')) {
      this.hold(kind);
    } else {
      this.give({ kind, x: 0, y: 0 });
    }
  }

  private hold (kind: Kind | undefined): void {
    this.held = kind;
    for (const [each, button] of this.buttons) button.setAttribute('aria-pressed', String(each === kind));
    this.form.hidden = kind === undefined;
    if (kind === undefined) return;
    const parts = this.kinds[kind];
    const takesTile = parts.includes('tile');
    this.hint.textContent = [
      `${kind}${parts.includes('person') ? ', for the chosen miner' : ''}.`,
      takesTile ? 'Click a tile, or type one.' : '',
      'Esc puts it down.'
    ].filter(Boolean).join(' ');
    this.tile.hidden = !takesTile;
    this.x.disabled = this.y.disabled = !takesTile; // or being empty would stop the form
    this.materialLabel.hidden = !parts.includes('material');
  }

  private send (at: Point): void {
    if (this.held === undefined) return;
    const parts = this.kinds[this.held];
    const { x, y } = parts.includes('tile') ? at : { x: 0, y: 0 };
    const material = parts.includes('material') ? { material: this.material.value as Material } : {};
    this.give({ kind: this.held, x, y, ...material });
  }
}

function tileInput (): HTMLInputElement {
  const input = document.createElement('input');
  Object.assign(input, { type: 'number', required: true, step: '1', min: String(-FURTHEST), max: String(FURTHEST) });
  return input;
}

function labelled (name: string, control: HTMLElement): HTMLLabelElement {
  const label = document.createElement('label');
  label.append(name, control);
  return label;
}
