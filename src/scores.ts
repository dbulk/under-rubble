import { load, save } from './storage.ts';

const TABLE_SIZE = 10;

export interface Entry { readonly initials: string, readonly score: number }

/** The best scores of everyone, this week and ever, highest first and ten at most */
export interface Tables { readonly week: readonly Entry[], readonly all: readonly Entry[] }

/** What the page around the game provides if it keeps public scores. A board is one set of tables, for games with several modes. */
export interface Scores {
  /** A new game has begun */
  start: () => void
  top: (board: string) => Promise<Tables>
  /** Resolves to the tables with this score in them. Rejects with an error named InitialsError if it won't have those initials. */
  submit: (board: string, initials: string, score: number) => Promise<Tables>
}

const makes = (table: readonly Entry[], score: number): boolean =>
  score > 0 && (table.length < TABLE_SIZE || score > table[table.length - 1].score);

export const makesTable = ({ week, all }: Tables, score: number): boolean => makes(week, score) || makes(all, score);

/** Where a score that was just added is, or -1. Of equal ones the latest is last. */
export const placeOf = (table: readonly Entry[], { initials, score }: Entry): number =>
  table.map((entry) => entry.initials === initials && entry.score === score).lastIndexOf(true);

/** One of the player's own. At is in ms since 1970, or 0 if it's not known. */
export interface MyScore { readonly score: number, readonly at: number }

const isMyScore = (value: unknown): value is MyScore =>
  typeof value === 'object' && value !== null &&
  'score' in value && typeof value.score === 'number' && 'at' in value && typeof value.at === 'number';

function loadMine (): MyScore[] {
  const saved = load('mine');
  return Array.isArray(saved) ? saved.filter(isMyScore) : [];
}

const tenBest = (entries: readonly MyScore[]): MyScore[] =>
  [...entries].sort((a, b) => b.score - a.score).slice(0, TABLE_SIZE);

/** The player's own ten best, kept in the browser */
export class MyScores {
  entries: readonly MyScore[] = loadMine();

  get best (): number {
    return this.entries.length > 0 ? this.entries[0].score : 0;
  }

  /** Takes in what other tabs have saved. What's only here stays, as storage may be blocked or full. */
  refresh (): void {
    const saved = loadMine();
    const unsaved = this.entries.filter(({ score, at }) => !saved.some((entry) => entry.score === score && entry.at === at));
    this.entries = tenBest([...saved, ...unsaved]);
  }

  /** Returns its place, or -1 if it's not among them */
  add (score: number, at: number): number {
    if (score <= 0) {
      return -1;
    }
    const entry = { score, at };
    this.refresh(); // or saving would erase what other tabs have added
    this.entries = tenBest([...this.entries, entry]);
    save('mine', this.entries);
    return this.entries.indexOf(entry);
  }
}
