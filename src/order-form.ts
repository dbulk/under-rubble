import { icon } from './icons.ts';
import { LONGEST_SIDE, TILES, type Material, type Point, type Size } from './core.ts';

export type Part = 'person' | 'tile' | 'material' | 'size';

/** An order without whose it is or when it's for */
export interface Wanted<Kind extends string> extends Point {
  readonly kind: Kind
  readonly material?: Material
  readonly size?: Size
}

const MATERIALS = TILES.filter(tile => tile !== 'air');
const FURTHEST = 1e9; // tiles, well inside what the simulation's 32 bits hold

/**
 * A button for each kind of order, made from their definition, and one for holding none. A kind that needs nothing
 * more is given at once, and those come last.
 * `choices` has the materials for a kind that doesn't take them all.
 * Any other is held until it's put down. It's aimed by pointing in the world, or typing a tile, and given to each tile clicked.
 */
export class OrderForm<Kind extends string> {
  private readonly kinds: Readonly<Record<Kind, readonly Part[]>>;
  private readonly choices: Readonly<Partial<Record<Kind, readonly Material[]>>> | undefined;
  private readonly give: (wanted: Wanted<Kind>) => void;
  private readonly buttons = new Map<Kind, HTMLButtonElement>();
  private readonly pointer = tool('pointer');
  private readonly form = document.createElement('form');
  private readonly hint = document.createElement('p');
  private readonly why = document.createElement('p');
  private readonly x = tileInput();
  private readonly y = tileInput();
  private readonly tile = document.createElement('div');
  private readonly material = document.createElement('select');
  private readonly materialLabel = labelled('material', this.material);
  private readonly wide = sizeInput();
  private readonly tall = sizeInput();
  private readonly size = document.createElement('div');
  private held: Kind | undefined;
  private pointed: Point | undefined;

  constructor (root: HTMLElement, kinds: Readonly<Record<Kind, readonly Part[]>>, give: (wanted: Wanted<Kind>) => void, choices?: Readonly<Partial<Record<Kind, readonly Material[]>>>) {
    this.kinds = kinds;
    this.choices = choices;
    this.give = give;

    const row = document.createElement('div');
    row.className = 'tools';
    this.pointer.title = 'Click a miner to choose them, or a place to walk to or dig';
    this.pointer.addEventListener('click', () => { this.hold(undefined); });
    const atOnce: HTMLElement[] = [];
    row.append(this.pointer);
    for (const kind of Object.keys(kinds) as Kind[]) {
      const button = tool(kind);
      button.addEventListener('click', () => { this.press(kind); });
      this.buttons.set(kind, button);
      if (this.needsMore(kind)) row.append(button);
      else atOnce.push(button);
    }
    if (atOnce.length > 0) row.append(document.createElement('hr'), ...atOnce);

    this.tile.className = 'row';
    this.tile.append(labelled('x', this.x), labelled('y', this.y));
    this.size.className = 'row';
    this.size.append(labelled('wide', this.wide), labelled('tall', this.tall));
    const submit = document.createElement('button');
    submit.textContent = 'Give';
    this.why.className = 'why';
    this.form.append(this.hint, this.why, this.tile, this.size, this.materialLabel, submit);
    this.form.addEventListener('submit', event => {
      event.preventDefault();
      this.send(this.typed());
    });
    root.append(this.form, row);
    this.hold(undefined);
  }

  /** Aims at the tile under the mouse, if it's over the world. One that's typed stays until this changes.
   * True if an order is being held that takes a tile. */
  point (tile: Point | undefined): boolean {
    if (tile?.x !== this.pointed?.x || tile?.y !== this.pointed?.y) {
      this.pointed = tile;
      this.aim(tile);
    }
    return this.takesTile();
  }

  /** Gives the order being held to a tile clicked in the world. False if there's none, or it doesn't take a tile. */
  click (tile: Point): boolean {
    if (!this.takesTile()) return false;
    this.aim(tile);
    if (this.form.reportValidity()) this.send(tile); // or a size is wrong, and it says so
    return true;
  }

  /** The order being held, as it would be given now. Undefined if there's none, it takes no tile, or something in the
   * form is missing or wrong. */
  aimed (): Wanted<Kind> | undefined {
    return this.takesTile() && this.form.checkValidity() ? this.wanted(this.typed()) : undefined;
  }

  /** Says why the order can't be given, or nothing if it can */
  warn (why = ''): void {
    if (this.why.textContent !== why) this.why.textContent = why;
    this.why.hidden = why === '';
  }

  /** False if nothing was being held */
  putDown (): boolean {
    const had = this.held !== undefined;
    this.hold(undefined);
    return had;
  }

  /** Than a miner, who is chosen already */
  private needsMore (kind: Kind): boolean {
    return this.kinds[kind].some(part => part !== 'person');
  }

  private takesTile (): boolean {
    return this.held !== undefined && this.kinds[this.held].includes('tile');
  }

  private aim (tile: Point | undefined): void {
    if (tile === undefined || !this.takesTile()) return;
    this.x.value = String(tile.x);
    this.y.value = String(tile.y);
  }

  private press (kind: Kind): void {
    if (this.held === kind) {
      this.hold(undefined);
    } else if (this.needsMore(kind)) {
      this.hold(kind);
    } else {
      this.give({ kind, x: 0, y: 0 });
    }
  }

  private hold (kind: Kind | undefined): void {
    this.held = kind;
    this.warn();
    this.pointer.setAttribute('aria-pressed', String(kind === undefined));
    for (const [each, button] of this.buttons) button.setAttribute('aria-pressed', String(each === kind));
    this.form.hidden = kind === undefined;
    if (kind === undefined) return;
    const parts = this.kinds[kind];
    const takesTile = this.takesTile();
    this.hint.textContent = [
      `${kind}${parts.includes('person') ? ', for the chosen miner' : ''}.`,
      parts.includes('size') ? 'The tile is the top left of it.' : '',
      takesTile ? 'Point at a tile and click, or type one.' : '',
      'Esc puts it down.'
    ].filter(Boolean).join(' ');
    this.tile.hidden = !takesTile;
    this.x.disabled = this.y.disabled = !takesTile; // or being empty would stop the form
    this.materialLabel.hidden = !parts.includes('material');
    if (!this.materialLabel.hidden) this.offer(this.choices?.[kind] ?? MATERIALS);
    this.size.hidden = !parts.includes('size');
    this.wide.disabled = this.tall.disabled = this.size.hidden;
    this.aim(this.pointed);
  }

  /** Keeps the one that was chosen, if it's there too */
  private offer (materials: readonly Material[]): void {
    const before = this.material.value as Material;
    this.material.replaceChildren(...materials.map(material => {
      const option = document.createElement('option');
      option.textContent = material; // and its value
      return option;
    }));
    if (materials.includes(before)) this.material.value = before;
  }

  private typed (): Point {
    return { x: Number(this.x.value), y: Number(this.y.value) };
  }

  private send (at: Point): void {
    const wanted = this.wanted(at);
    if (wanted) this.give(wanted);
  }

  private wanted (at: Point): Wanted<Kind> | undefined {
    if (this.held === undefined) return undefined;
    const parts = this.kinds[this.held];
    const { x, y } = parts.includes('tile') ? at : { x: 0, y: 0 };
    const material = parts.includes('material') ? { material: this.material.value as Material } : {};
    const size = parts.includes('size') ? { size: { wide: Number(this.wide.value), tall: Number(this.tall.value) } } : {};
    return { kind: this.held, x, y, ...material, ...size };
  }
}

function tool (name: string): HTMLButtonElement {
  const button = document.createElement('button');
  button.type = 'button';
  button.append(icon(name) ?? '', name);
  return button;
}

function tileInput (): HTMLInputElement {
  const input = document.createElement('input');
  Object.assign(input, { type: 'number', required: true, step: '1', min: String(-FURTHEST), max: String(FURTHEST) });
  return input;
}

function sizeInput (): HTMLInputElement {
  const input = document.createElement('input');
  Object.assign(input, { type: 'number', required: true, step: '1', min: '1', max: String(LONGEST_SIDE), value: '5' });
  return input;
}

function labelled (name: string, control: HTMLElement): HTMLLabelElement {
  const label = document.createElement('label');
  label.append(name, control);
  return label;
}
