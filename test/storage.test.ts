import assert from 'node:assert/strict';
import { test } from 'node:test';
import { load, save } from '../src/storage.ts';

function useStorage (descriptor: PropertyDescriptor): void {
  Object.defineProperty(globalThis, 'localStorage', { ...descriptor, configurable: true });
}

test('what is saved can be loaded, and anything unreadable is ignored', () => {
  const items = new Map<string, string>();
  useStorage({
    value: {
      getItem: (key: string) => items.get(key) ?? null,
      setItem: (key: string, value: string) => { items.set(key, value); }
    }
  });
  assert.equal(load('best'), null);
  save('best', 4.5);
  assert.equal(load('best'), 4.5);
  for (const key of items.keys()) {
    items.set(key, '{');
  }
  assert.equal(load('best'), null);
});

test('blocked storage is no trouble', () => {
  useStorage({ get: () => { throw new Error('blocked'); } });
  save('best', 4.5);
  assert.equal(load('best'), null);
});
