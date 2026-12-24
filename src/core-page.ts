import wasm from 'core.wasm';
import { CHUNK, TICKS_PER_SECOND, labLine, type Order, type Point } from './core.ts';
import type { News, Reply, Request } from './core-worker.ts';
import { holds, keyOf, type Area, type Piece } from './watch.ts';

const [SMALLEST, LARGEST] = [2, 64]; // pixels a tile
const STILL = 4; // pixels the pointer can move and still be clicking
// By tile number: air, earth, stone, coal, copper, iron, granite, trunk, bedrock
const COLORS = [[126, 166, 196], [121, 85, 58], [112, 110, 112], [8, 8, 12], [201, 120, 62], [186, 160, 140], [78, 74, 92], [92, 62, 36], [20, 18, 22]];

const canvas = document.querySelector('canvas')!;
const output = document.querySelector('output')!;
const context = canvas.getContext('2d')!;
const worker = new Worker(new URL('./core-worker.ts', import.meta.url), { type: 'module' });
const ask = (request: Request): void => { worker.postMessage(request); };

/** Only the chunks on screen, as the worker counts on the rest being thrown away */
const chunks = new Map<string, Piece & { readonly picture: OffscreenCanvas }>();
let area: Area = { left: 0, top: 0, wide: 0, tall: 0 };
const camera = { x: 0, y: 0, zoom: 12 }; // the tile in the middle, and pixels a tile
let news: News | undefined;
let heard = 0; // when its tick came
let hash: News['hash'];
const seed = BigInt(new URLSearchParams(location.search).get('seed') ?? 1);
const orders: Order[] = []; // every one given, which with the seed is all it takes to run it again
let copied = 0; // when

function paint ({ front, back }: Piece): OffscreenCanvas {
  const picture = new OffscreenCanvas(CHUNK, CHUNK);
  const tiles = picture.getContext('2d')!;
  const image = tiles.createImageData(CHUNK, CHUNK);
  for (let i = 0; i < front.length; i++) {
    const wall = front[i] === 0 && back[i] !== 0; // a cave, which shows the wall behind it in the dark
    const [red, green, blue] = COLORS[wall ? back[i] : front[i]];
    const light = wall ? 0.35 : 1;
    image.data.set([red * light, green * light, blue * light, 255], i * 4);
  }
  tiles.putImageData(image, 0, 0);
  return picture;
}

worker.addEventListener('message', ({ data }: MessageEvent<Reply>) => {
  if (data.type === 'failed') {
    output.textContent = data.why;
    return;
  }
  if (data.type === 'ordered') {
    orders.push(data.order);
    return;
  }
  if (news === undefined) {
    goToMiner(data);
    requestAnimationFrame(frame);
  }
  if (data.tick !== news?.tick) heard = performance.now();
  news = data;
  hash = data.hash ?? hash;
  for (const piece of data.pieces) {
    if (holds(area, piece)) chunks.set(keyOf(piece.x, piece.y), { ...piece, picture: paint(piece) });
  }
});
worker.addEventListener('error', ({ message }) => { output.textContent = message || 'The worker could not start.'; });

function goToMiner ({ person }: News): void {
  camera.x = person.at.x + 0.5;
  camera.y = person.at.y + 0.5;
}

/** The place in the world, in tiles, under one on the page */
function toWorld (x: number, y: number): Point {
  return { x: camera.x + (x - canvas.clientWidth / 2) / camera.zoom, y: camera.y + (y - canvas.clientHeight / 2) / camera.zoom };
}

function watchScreen (): void {
  const first = toWorld(0, 0);
  const last = toWorld(canvas.clientWidth, canvas.clientHeight);
  const left = Math.floor(first.x / CHUNK);
  const top = Math.floor(first.y / CHUNK);
  const wide = Math.ceil(last.x / CHUNK) - left;
  const tall = Math.ceil(last.y / CHUNK) - top;
  if (left === area.left && top === area.top && wide === area.wide && tall === area.tall) return;
  area = { left, top, wide, tall };
  for (const [key, chunk] of chunks) {
    if (!holds(area, chunk)) chunks.delete(key);
  }
  ask({ type: 'watch', area });
}

function frame (time: number): void {
  requestAnimationFrame(frame);
  const width = Math.round(canvas.clientWidth * devicePixelRatio);
  const height = Math.round(canvas.clientHeight * devicePixelRatio);
  if (canvas.width !== width || canvas.height !== height) {
    canvas.width = width;
    canvas.height = height;
  }
  watchScreen();

  const scale = camera.zoom * devicePixelRatio;
  const across = (x: number) => Math.round((x - camera.x) * scale + width / 2);
  const down = (y: number) => Math.round((y - camera.y) * scale + height / 2);
  // From edge to edge in whole pixels, so there are no gaps between neighbours
  const box = (x: number, y: number, size: number) => [across(x), down(y), across(x + size) - across(x), down(y + size) - down(y)] as const;
  context.clearRect(0, 0, width, height);
  context.imageSmoothingEnabled = false;
  for (const { x, y, picture } of chunks.values()) context.drawImage(picture, ...box(x * CHUNK, y * CHUNK, CHUNK));

  const { person: { doing, at, to, part, lasts, jobs, carrying }, tick } = news!;
  // Nothing changes between ticks, so the part of one gone by since can be filled in
  const since = Math.min(1, Math.max(0, time - heard) / 1000 * TICKS_PER_SECOND);
  const done = lasts === 0 ? 0 : Math.min(1, part + since / lasts);
  if (doing === 'digging') {
    context.fillStyle = `rgb(255 255 255 / ${done * 0.6})`;
    context.fillRect(...box(to.x, to.y, 1));
  }
  const moved = doing === 'moving' ? done : 0;
  context.fillStyle = '#ffc933';
  context.fillRect(...box(at.x + (to.x - at.x) * moved, at.y + (to.y - at.y) * moved, 1));
  output.textContent = `Click to dig, or to walk to somewhere open. Esc stops.\nDrag to look around, scroll to zoom. Home goes back to the miner.\nC copies this run for the lab${time - copied < 2000 && copied > 0 ? ': copied' : ''}.\ntick ${tick}, ${doing}, ${jobs} to do, carrying ${carrying}\n${hash ? `${hash.value} at tick ${hash.tick}` : ''}`;
}

let press: { readonly id: number, readonly x: number, readonly y: number, dragging: boolean } | undefined;
canvas.addEventListener('pointerdown', event => {
  if (press !== undefined || event.button !== 0) return;
  press = { id: event.pointerId, x: event.offsetX, y: event.offsetY, dragging: false };
  canvas.setPointerCapture(event.pointerId);
});
let last: Point = { x: 0, y: 0 };
canvas.addEventListener('pointermove', event => {
  const here = { x: event.offsetX, y: event.offsetY };
  if (press?.id === event.pointerId) {
    if (!press.dragging && Math.hypot(here.x - press.x, here.y - press.y) > STILL) {
      press.dragging = true;
      last = press;
    }
    if (press.dragging) {
      camera.x -= (here.x - last.x) / camera.zoom;
      camera.y -= (here.y - last.y) / camera.zoom;
      last = here;
    }
  }
});
canvas.addEventListener('pointerup', event => {
  if (press?.id !== event.pointerId) return;
  if (!press.dragging) give(toWorld(press.x, press.y));
  press = undefined;
});
canvas.addEventListener('pointercancel', event => {
  if (press?.id === event.pointerId) press = undefined;
});

function give (place: Point): void {
  const [x, y] = [Math.floor(place.x), Math.floor(place.y)];
  const [chunkX, chunkY] = [Math.floor(x / CHUNK), Math.floor(y / CHUNK)];
  const chunk = chunks.get(keyOf(chunkX, chunkY));
  if (chunk === undefined) return; // it isn't there to be seen yet
  const open = chunk.front[(y - chunkY * CHUNK) * CHUNK + x - chunkX * CHUNK] === 0;
  ask({ type: 'order', kind: open ? 'walk' : 'dig', x, y });
}

canvas.addEventListener('wheel', event => {
  event.preventDefault();
  const pixels = event.deltaY * (event.deltaMode === WheelEvent.DOM_DELTA_PIXEL ? 1 : 30);
  const before = toWorld(event.offsetX, event.offsetY);
  camera.zoom = Math.min(LARGEST, Math.max(SMALLEST, camera.zoom * Math.exp(-pixels / 500)));
  const after = toWorld(event.offsetX, event.offsetY);
  camera.x += before.x - after.x; // what's under the pointer stays there
  camera.y += before.y - after.y;
}, { passive: false });

async function copyRun (): Promise<void> {
  if (news === undefined) return;
  const line = labLine(seed, news.tick, orders);
  try {
    await navigator.clipboard.writeText(line);
    copied = performance.now();
  } catch { // it needs permission, and an address that's secure or on this machine
    prompt('Copy this:', line);
  }
}

addEventListener('keydown', ({ key, ctrlKey, metaKey }) => {
  if (key.toLowerCase() === 'c' && !ctrlKey && !metaKey) void copyRun();
  if (key === 'Escape') ask({ type: 'order', kind: 'stop', x: 0, y: 0 });
  if (key === 'Home' && news !== undefined) goToMiner(news);
});

// The world waits while nobody can see it
const play = (): void => { ask({ type: 'play', on: !document.hidden }); };
document.addEventListener('visibilitychange', play);

ask({ type: 'start', wasm: new URL(wasm, location.href).href, seed });
play();
