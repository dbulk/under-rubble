// Games on one site share storage, so every key starts with the game's name
const PREFIX = 'game-template:';

// Storage can be blocked (private browsing, cookie settings) or full. The game
// still plays then; it just won't remember anything.
export function load (key: string): unknown {
  try {
    return JSON.parse(localStorage.getItem(PREFIX + key) ?? 'null');
  } catch {
    return null;
  }
}

export function save (key: string, value: unknown): void {
  try {
    localStorage.setItem(PREFIX + key, JSON.stringify(value));
  } catch { /* As above */ }
}
