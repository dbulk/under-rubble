import assert from 'node:assert/strict';
import { beforeEach, test } from 'node:test';
import { loadWorld, saveWorld } from '../src/saves.ts';

// Just enough of IndexedDB: transactions run one after another, as ones that write do, and complete after their last request
const stored = new Map<string, unknown>();
let failing = false;

interface Request { result?: unknown, onsuccess?: () => void, onerror?: () => void }
interface Transaction { objectStore: () => object, oncomplete?: () => void }

let last = Promise.resolve();

function transaction (): Transaction {
  const waiting: (() => void)[] = [];
  const ask = (act: () => unknown): Request => {
    const request: Request = {};
    waiting.push(() => {
      if (failing) {
        request.onerror?.();
      } else {
        request.result = act();
        request.onsuccess?.();
      }
    });
    return request;
  };
  const made: Transaction = {
    objectStore: () => ({ get: (key: string) => ask(() => stored.get(key)), put: (value: unknown, key: string) => ask(() => { stored.set(key, value); }) })
  };
  last = last.then(async () => {
    await new Promise((resolve) => { setImmediate(resolve); });
    for (const answer of waiting) { // it grows as it goes
      answer();
    }
    made.oncomplete?.();
  });
  return made;
}

Object.defineProperty(globalThis, 'indexedDB', {
  value: {
    open: () => {
      const request: Request = { result: { transaction } };
      setImmediate(() => { request.onsuccess?.(); });
      return request;
    }
  }
});

const settle = (): Promise<void> => new Promise((resolve) => { setTimeout(resolve, 20); });
const copies = (): unknown[] => [...stored].filter(([key]) => key.startsWith('refused-')).map(([, value]) => value);

beforeEach(() => {
  stored.clear();
  failing = false;
});

test('a world that can be used is written over, with no copy', async () => {
  stored.set('world', 'old');
  assert.equal(await loadWorld((data) => data), 'old');
  await saveWorld('new');
  await settle();
  assert.deepEqual([...stored], [['world', 'new']]);
});

test('with nothing stored there is nothing to load or copy', async () => {
  assert.equal(await loadWorld((data) => data), undefined);
  await saveWorld('new');
  await settle();
  assert.deepEqual([...stored], [['world', 'new']]);
});

test('one that is refused is copied once before it is written over', async () => {
  stored.set('world', 'odd');
  assert.equal(await loadWorld(() => undefined), undefined);
  await Promise.all([saveWorld('new'), saveWorld('newer')]);
  await settle();
  await saveWorld('newest');
  await settle();
  assert.equal(stored.get('world'), 'newest');
  assert.deepEqual(copies(), ['odd']);
});

test('one that cannot be read, or that breaks what reads it, is left alone', async () => {
  stored.set('world', 'old');
  failing = true;
  assert.equal(await loadWorld((data) => data), undefined);
  failing = false;
  await saveWorld('new');
  await settle();
  assert.deepEqual([...stored], [['world', 'old']]);
  assert.equal(await loadWorld(() => { throw new Error('broken'); }), undefined);
  await saveWorld('new');
  await settle();
  assert.deepEqual([...stored], [['world', 'old']]);
});
