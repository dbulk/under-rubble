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

export async function loadWorld (): Promise<unknown> {
  try {
    const request = (await open()).transaction(STORE).objectStore(STORE).get(KEY);
    return await new Promise((resolve, reject) => {
      request.onsuccess = () => { resolve(request.result); };
      request.onerror = () => { reject(request.error ?? new Error('Not read')); };
    });
  } catch {
    return undefined;
  }
}

export async function saveWorld (value: unknown): Promise<void> {
  try {
    (await open()).transaction(STORE, 'readwrite').objectStore(STORE).put(value, KEY);
  } catch { /* As above */ }
}
