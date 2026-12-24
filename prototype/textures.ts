// The patterns on tiles, as little squares of color on a grid, and which tiles get edges. No DOM, so it can be tested.
import { seeded, type Random } from './random.ts';
import type { World } from './world.ts';

/** Squares across a texture */
export const TEXELS = 16;
/** Versions of each, so that neighbors differ */
export const VARIANTS = 8;

export const BASE = {
  earth: '#7a5236',
  stone: '#7b7c84',
  granite: '#57475f',
  planks: '#b98a54',
  coal: '#1f1f24',
  copper: '#e07b39',
  iron: '#f0d2bd',
  grass: '#5d9c3f'
} as const;

export type Dot = (color: string, x: number, y: number, across?: number, down?: number) => void;
type Pattern = (dot: Dot, random: Random) => void;

const upTo = (random: Random, count: number): number => Math.floor(random() * count);

const speckle = (dot: Dot, random: Random, count: number, colors: readonly string[], longest = 1): void => {
  for (let i = 0; i < count; i++) {
    const across = 1 + upTo(random, longest);
    dot(colors[i % colors.length], upTo(random, TEXELS - across + 1), upTo(random, TEXELS), across, 1);
  }
};

const stone: Pattern = (dot, random) => {
  dot(BASE.stone, 0, 0, TEXELS, TEXELS);
  for (let i = 0; i < 6; i++) {
    const [across, down] = [3 + upTo(random, 3), 2 + upTo(random, 2)];
    dot(i % 2 === 0 ? '#74757d' : '#84858d', upTo(random, TEXELS - across), upTo(random, TEXELS - down), across, down);
  }
  for (let i = 0; i < 2; i++) { // cracks
    let [x, y] = [2 + upTo(random, 8), 2 + upTo(random, 10)];
    for (let j = 0; j < 4; j++) {
      dot('#5f6068', x, y, 2, 1);
      x += 1;
      y += upTo(random, 2);
    }
  }
};

/** Each ore is told apart by the shape of its bits, not only their color */
export const PATTERNS = {
  earth: (dot, random) => {
    dot(BASE.earth, 0, 0, TEXELS, TEXELS);
    speckle(dot, random, 30, ['#6a452d', '#88603f'], 2);
    for (let i = 0; i < 2; i++) { // pebbles
      const [x, y] = [1 + upTo(random, 12), 1 + upTo(random, 12)];
      dot('#573823', x, y + 1, 3, 2);
      dot('#9a7656', x, y, 2, 2);
    }
  },
  stone,
  granite: (dot, random) => { // all grains
    dot(BASE.granite, 0, 0, TEXELS, TEXELS);
    speckle(dot, random, 75, ['#3b2f43', '#6e5b78', '#3b2f43', '#6e5b78', '#b094a2']);
  },
  coal: (dot, random) => { // lumps, one big and two small
    stone(dot, random);
    const lump = (x: number, y: number, size: number): void => {
      dot(BASE.coal, x + 1, y, size - 2, size);
      dot(BASE.coal, x, y + 1, size, size - 2);
      dot('#60616e', x + 1, y + 1, 2, 1);
    };
    const flip = upTo(random, 2) * 7;
    lump(1 + flip + upTo(random, 2), 1 + upTo(random, 3), 7);
    lump(10 - flip + upTo(random, 2), 3 + upTo(random, 4), 4);
    lump(3 + upTo(random, 8), 10 + upTo(random, 2), 4);
  },
  copper: (dot, random) => { // a vein running slantwise
    stone(dot, random);
    const shift = upTo(random, 3) - 1;
    for (let x = 1; x < TEXELS - 1; x++) {
      const y = Math.max(1, Math.min(TEXELS - 5, TEXELS - 3 - x + shift + upTo(random, 2)));
      dot('#4a2513', x, y + 3, 1, 1);
      dot(BASE.copper, x, y, 1, 3);
      dot('#ffb377', x, y, 1, 1);
    }
  },
  iron: (dot, random) => { // flat bands
    stone(dot, random);
    for (const top of [2, 7, 12]) {
      const [x, y, across] = [1 + upTo(random, 5), top + upTo(random, 2) - 1, 8 + upTo(random, 3)];
      dot('#43302a', x, y + 2, across, 1);
      dot(BASE.iron, x, y, across, 2);
    }
  },
  planks: (dot, random) => {
    dot(BASE.planks, 0, 0, TEXELS, TEXELS);
    for (const top of [0, 5, 10]) {
      speckle((color, x, _, across) => { dot(color, x, top + 1 + upTo(random, 3), across); }, random, 4, ['#a57845', '#c99b63'], 4);
      dot('#7a552d', 0, top + 4, TEXELS, 1);
      dot('#7a552d', upTo(random, TEXELS), top, 1, 4);
    }
    dot('#a57845', 0, 15, TEXELS, 1);
  },
  grass: (dot, random) => {
    for (let x = 0; x < TEXELS; x++) {
      const down = 3 + (random() < 0.4 ? 1 + upTo(random, 2) : 0);
      dot(BASE.grass, x, 0, 1, down);
      dot(random() < 0.6 ? '#86c455' : BASE.grass, x, 0, 1, 1);
      dot('rgba(0,0,0,.3)', x, down, 1, 1);
    }
  },
  // The rough sides of what faces something open: lit from above, and in shadow elsewhere
  top: (dot, random) => {
    for (let x = 0; x < TEXELS; x++) {
      dot('rgba(255,255,255,.35)', x, 0, 1, 1);
      dot('rgba(255,255,255,.18)', x, 1, 1, upTo(random, 3));
    }
  },
  bottom: (dot, random) => {
    for (let x = 0; x < TEXELS; x++) {
      const down = 1 + upTo(random, 3);
      dot('rgba(0,0,0,.5)', x, TEXELS - down, 1, down);
    }
  },
  left: (dot, random) => {
    for (let y = 0; y < TEXELS; y++) {
      dot('rgba(0,0,0,.4)', 0, y, 1 + upTo(random, 2), 1);
    }
  },
  right: (dot, random) => {
    for (let y = 0; y < TEXELS; y++) {
      const across = 1 + upTo(random, 2);
      dot('rgba(0,0,0,.4)', TEXELS - across, y, across, 1);
    }
  }
} satisfies Record<string, Pattern>;

export type PatternName = keyof typeof PATTERNS;
export const PATTERN_NAMES = Object.keys(PATTERNS) as PatternName[];

/** Draws one version of a pattern, the same every time */
export function pattern (name: PatternName, version: number, dot: Dot): void {
  PATTERNS[name](dot, seeded(PATTERN_NAMES.indexOf(name) * VARIANTS + version + 1));
}

/** Which version a place has. It's a hash, so it's always the same and doesn't repeat in any way that shows. */
export function variant (x: number, y: number): number {
  let hash = Math.imul(x, 374761393) ^ Math.imul(y, 668265263);
  hash = Math.imul(hash ^ (hash >>> 13), 1274126177);
  return ((hash ^ (hash >>> 16)) >>> 0) % VARIANTS;
}

export const TOP = 1;
export const RIGHT = 2;
export const BOTTOM = 4;
export const LEFT = 8;

/** The sides of a tile that face something open. Outside the world is solid. */
export function openSides (world: World, x: number, y: number): number {
  return (world.solid(x, y - 1) ? 0 : TOP) | (world.solid(x + 1, y) ? 0 : RIGHT) |
    (world.solid(x, y + 1) ? 0 : BOTTOM) | (world.solid(x - 1, y) ? 0 : LEFT);
}

/** Whether earth here has grass on it, which takes open sky just above, and no water */
export function grassy (world: World, x: number, y: number): boolean {
  return y > 0 && !world.solid(x, y - 1) && !world.underground(x, y - 1) && world.water.get(x, y - 1) === 0;
}
