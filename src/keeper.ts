/** Keeps one world in the browser, for when the page is opened again. Storage can be blocked or full, so anything here
 * can fail, and the world has to go on without it. */
import type { Changed, Core, Order, Sim } from './core.ts';

const DATABASE = 'under-rubble-core'; // and not the prototype's
const START = 'start'; // one record, under its own name: everything but the land
const CHUNKS = 'chunks'; // by [y, x], which is the order they're loaded in
const ORDERS = 'orders'; // those given since the last save, by how many there were before
const STORES = [START, CHUNKS, ORDERS];

type Packed = Uint8Array<ArrayBuffer>;

/** What the page needs to know about a world, and can't tell from a save */
export interface About {
  readonly seed: bigint
  /** How many joined at the start, from number 2 */
  readonly miners: number
}

interface Start extends About {
  /** Different for every save, to tell whether anyone else has written since */
  readonly mark: string
  readonly save: Packed
}

export interface Kept {
  readonly about: About
  readonly sim: Sim
  /** Every one given so far, in order. Add new ones to this list itself, as it's where the keeper finds them. */
  readonly orders: Order[]
  readonly keeper: Keeper
}

async function through (bytes: BlobPart, stream: CompressionStream | DecompressionStream): Promise<Packed> {
  return new Uint8Array(await new Response(new Blob([bytes]).stream().pipeThrough(stream)).arrayBuffer());
}
// Gzip ends in a checksum, so unpacking something damaged throws
const pack = (bytes: BlobPart): Promise<Packed> => through(bytes, new CompressionStream('gzip'));
const unpack = (packed: Packed): Promise<Packed> => through(packed, new DecompressionStream('gzip'));

function open (): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open(DATABASE, 1); // throws or fails if it's blocked
    request.onupgradeneeded = () => { for (const name of STORES) request.result.createObjectStore(name); };
    request.onsuccess = () => { resolve(request.result); };
    request.onerror = () => { reject(request.error ?? new Error('No storage')); };
  });
}

/** Resolves once everything asked for in it has been done, or fails with none of it done */
function finished (transaction: IDBTransaction): Promise<void> {
  return new Promise((resolve, reject) => {
    transaction.oncomplete = () => { resolve(); };
    transaction.onabort = () => { reject(transaction.error ?? new Error('Not stored')); };
  });
}

const keyOf = ({ x, y }: Changed): string => `${x},${y}`;

/** Writes a world as it goes on, each time only what has changed since the last */
export class Keeper {
  private readonly database: IDBDatabase;
  private readonly about: About;
  private readonly sim: Sim;
  private readonly orders: readonly Order[];
  /** Of the last save. Without one everything is written, in place of whatever is there. */
  private mark: string | undefined;
  private chunks = new Map<string, number>(); // how many times each had been changed by then
  private given = 0; // how many orders there were
  private writing: Promise<void> | undefined;
  private next: Promise<void> | undefined;

  /** The orders are every one given, to which more are added as they're given */
  constructor (database: IDBDatabase, about: About, sim: Sim, orders: readonly Order[], mark?: string) {
    this.database = database;
    this.about = about;
    this.sim = sim;
    this.orders = orders;
    this.mark = mark;
    if (mark !== undefined) this.note(sim.changed(), orders.length);
  }

  /** Writes the world as it is now, or as it is once the last one is written. Fails if it can't be, and then what's
   * stored is as it was. */
  save (): Promise<void> {
    if (this.writing === undefined) {
      this.writing = this.write().finally(() => { this.writing = undefined; });
      return this.writing;
    }
    // One wait does for everyone who asks meanwhile
    return this.next ??= this.writing.catch(() => { /* whoever asked for that one hears */ }).then(() => {
      this.next = undefined;
      return this.save();
    });
  }

  private async write (): Promise<void> {
    if (await this.put()) return;
    // Another page has kept a world since, whose chunks can't be mixed with these. The last to write wins.
    this.mark = undefined;
    await this.put();
  }

  /** False, with nothing written, if what's there isn't what this last wrote */
  private async put (): Promise<boolean> {
    const last = this.mark;
    const before = last === undefined ? 0 : this.given;
    // All from the same tick, so nothing is waited for until it has been copied
    const all = this.sim.changed();
    const chunks = all.filter(chunk => last === undefined || this.chunks.get(keyOf(chunk)) !== chunk.changes)
      .map(({ x, y }) => ({ key: [y, x], bytes: this.sim.saveChunk(x, y) }));
    const save = this.sim.saveStart();
    const orders = this.orders.slice(before);

    const packed: { key: number[], bytes: Packed }[] = [];
    for (const { key, bytes } of chunks) packed.push({ key, bytes: await pack(bytes) });
    const start: Start = { ...this.about, mark: `${Date.now()}-${Math.random()}`, save: await pack(save) };
    const log = orders.length > 0 ? await pack(JSON.stringify(orders)) : undefined;

    const transaction = this.database.transaction(STORES, 'readwrite');
    const done = finished(transaction);
    let same = true;
    const request: IDBRequest<Start | undefined> = transaction.objectStore(START).get(START);
    request.onsuccess = () => { // where anything thrown undoes it all
      same = last === undefined || request.result?.mark === last;
      if (!same) return;
      if (last === undefined) {
        for (const name of STORES) transaction.objectStore(name).clear();
      }
      for (const { key, bytes } of packed) transaction.objectStore(CHUNKS).put(bytes, key);
      if (log) transaction.objectStore(ORDERS).put(log, before);
      transaction.objectStore(START).put(start, START);
    };
    await done;
    if (!same) return false;
    this.mark = start.mark;
    this.note(all, before + orders.length);
    return true;
  }

  private note (chunks: readonly Changed[], given: number): void {
    this.chunks = new Map(chunks.map(chunk => [keyOf(chunk), chunk.changes]));
    this.given = given;
  }
}

/** Starts keeping a new world, which takes the place of the last one when it's first saved */
export async function keepNew (about: About, sim: Sim, orders: readonly Order[]): Promise<Keeper> {
  return new Keeper(await open(), about, sim, orders);
}

/**
 * The world that was kept, to carry on. Undefined if there's none, or it isn't one that's wanted. `refused` if it's
 * damaged or from another version. Fails if it couldn't be read, when it may be fine and so shouldn't be written over.
 */
export async function loadKept (core: Core, wanted: (about: About) => boolean): Promise<Kept | 'refused' | undefined> {
  const database = await open();
  const transaction = database.transaction(STORES); // one, so that it's all from the same save
  const done = finished(transaction);
  const starts: IDBRequest<Start | undefined> = transaction.objectStore(START).get(START);
  let chunks: IDBRequest<Packed[]> | undefined;
  let logs: IDBRequest<Packed[]> | undefined;
  starts.onsuccess = () => {
    if (starts.result === undefined || !wanted(starts.result)) return;
    chunks = transaction.objectStore(CHUNKS).getAll();
    logs = transaction.objectStore(ORDERS).getAll();
  };
  await done;
  const start = starts.result;
  if (start === undefined || chunks === undefined || logs === undefined) {
    database.close();
    return undefined;
  }

  const about = { seed: start.seed, miners: start.miners };
  try {
    const parts = [await unpack(start.save)];
    for (const chunk of chunks.result) parts.push(await unpack(chunk));
    const orders: Order[] = [];
    for (const log of logs.result) {
      for (const order of JSON.parse(new TextDecoder().decode(await unpack(log))) as Order[]) orders.push(order);
    }
    const sim = core.loadParts(parts);
    if (sim) return { about, sim, orders, keeper: new Keeper(database, about, sim, orders, start.mark) };
  } catch { /* It's damaged */ }
  database.close();
  return 'refused';
}
