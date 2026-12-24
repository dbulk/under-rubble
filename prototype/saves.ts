// The world is too big for localStorage. As there, storage can be blocked or full, and the game still plays then.
const DATABASE = 'under-rubble';
const STORE = 'saves';
const KEY = 'world';

let database: Promise<IDBDatabase> | undefined;

const open = (): Promise<IDBDatabase> => database ??= new Promise((resolve, reject) => {
  const request = indexedDB.open(DATABASE, 1); // throws or fails if it's blocked
  request.onupgradeneeded = () => { request.result.createObjectStore(STORE); };
  request.onsuccess = () => { resolve(request.result); };
  request.onerror = () => { reject(request.error ?? new Error('No storage')); };
});

// What's stored may only be written over once it's been used. One that can't be is copied first, and one that can't be read is left alone.
let refused = false;
let unread = false;

/** Makes what it can of the stored world. Undefined if there's none, or none that can be used. */
export async function loadWorld<T> (use: (data: unknown) => T | undefined): Promise<T | undefined> {
  try {
    const request = (await open()).transaction(STORE).objectStore(STORE).get(KEY);
    const data: unknown = await new Promise((resolve, reject) => {
      request.onsuccess = () => { resolve(request.result); };
      request.onerror = () => { reject(request.error ?? new Error('Not read')); };
    });
    const used = data === undefined ? undefined : use(data);
    refused = data !== undefined && used === undefined;
    unread = false;
    return used;
  } catch {
    unread = true;
    return undefined;
  }
}

export async function saveWorld (value: unknown): Promise<void> {
  if (unread) {
    return;
  }
  try {
    const transaction = (await open()).transaction(STORE, 'readwrite');
    const store = transaction.objectStore(STORE);
    if (!refused) {
      store.put(value, KEY);
      return;
    }
    // In one transaction, so it isn't written over unless the copy is made. Each copy has a key of its own.
    const request = store.get(KEY);
    request.onsuccess = () => {
      if (refused) { // or an earlier one has just done it
        store.put(request.result, `refused-${Date.now()}`);
      }
      store.put(value, KEY);
    };
    transaction.oncomplete = () => { refused = false; };
  } catch { /* As above */ }
}
