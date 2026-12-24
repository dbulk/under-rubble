import url from 'core.wasm';
import { CHUNK, TICKS_PER_SECOND, loadCore } from './core.ts';

const [WIDE, TALL] = [4, 3]; // chunks
const ZOOM = 8; // pixels a tile
// By tile number: air, earth, stone, coal, copper, iron, granite, trunk, bedrock
const COLORS = [[126, 166, 196], [121, 85, 58], [112, 110, 112], [8, 8, 12], [201, 120, 62], [186, 160, 140], [78, 74, 92], [92, 62, 36], [20, 18, 22]];

const sim = (await loadCore(fetch(url))).start(BigInt(new URLSearchParams(location.search).get('seed') ?? 1));
const start = sim.person(1)!.at;
const [left, top] = [Math.floor(start.x / CHUNK) - WIDE / 2, Math.floor(start.y / CHUNK) - 1];
const canvas = document.querySelector('canvas')!;
const output = document.querySelector('output')!;
canvas.width = WIDE * CHUNK * ZOOM;
canvas.height = TALL * CHUNK * ZOOM;
const context = canvas.getContext('2d')!;
context.imageSmoothingEnabled = false;
const land = new OffscreenCanvas(WIDE * CHUNK, TALL * CHUNK);
const tiles = land.getContext('2d')!;
const image = tiles.createImageData(CHUNK, CHUNK);

function drawLand (): void {
  for (let y = top; y < top + TALL; y++) {
    for (let x = left; x < left + WIDE; x++) {
      const { front, back } = sim.look(x, y);
      for (let i = 0; i < front.length; i++) {
        const wall = front[i] === 0 && back[i] !== 0; // a cave, which shows the wall behind it in the dark
        const [red, green, blue] = COLORS[wall ? back[i] : front[i]];
        const light = wall ? 0.35 : 1;
        image.data[i * 4] = red * light;
        image.data[i * 4 + 1] = green * light;
        image.data[i * 4 + 2] = blue * light;
        image.data[i * 4 + 3] = 255;
      }
      tiles.putImageData(image, (x - left) * CHUNK, (y - top) * CHUNK);
    }
  }
}

canvas.addEventListener('pointerdown', event => {
  const x = left * CHUNK + Math.floor(event.offsetX / canvas.clientWidth * WIDE * CHUNK);
  const y = top * CHUNK + Math.floor(event.offsetY / canvas.clientHeight * TALL * CHUNK);
  const { front } = sim.look(Math.floor(x / CHUNK), Math.floor(y / CHUNK));
  const open = front[(y - Math.floor(y / CHUNK) * CHUNK) * CHUNK + x - Math.floor(x / CHUNK) * CHUNK] === 0;
  sim.order({ tick: sim.now() + 1, person: 1, kind: open ? 'walk' : 'dig', x, y });
});
addEventListener('keydown', ({ key }) => {
  if (key === 'Escape') sim.order({ tick: sim.now() + 1, person: 1, kind: 'stop', x: 0, y: 0 });
});

let last = performance.now();
let owed = 0; // ticks, and the part of one gone by
function frame (time: number): void {
  owed = Math.min(owed + (time - last) / 1000 * TICKS_PER_SECOND, 5); // a page that was hidden doesn't catch up
  last = time;
  if (owed >= 1) {
    sim.tick(Math.floor(owed));
    owed %= 1;
    drawLand();
  }
  const { doing, at, to, part, jobs } = sim.person(1)!;
  const moved = doing === 'moving' ? part : 0;
  context.drawImage(land, 0, 0, canvas.width, canvas.height);
  if (doing === 'digging') {
    context.fillStyle = `rgb(255 255 255 / ${part * 0.6})`;
    context.fillRect((to.x - left * CHUNK) * ZOOM, (to.y - top * CHUNK) * ZOOM, ZOOM, ZOOM);
  }
  context.fillStyle = '#ffc933';
  context.fillRect((at.x + (to.x - at.x) * moved - left * CHUNK) * ZOOM, (at.y + (to.y - at.y) * moved - top * CHUNK) * ZOOM, ZOOM, ZOOM);
  output.textContent = `Click to dig, or to walk to somewhere open. Esc stops.\ntick ${sim.now()}, ${doing}, ${jobs} to do, ${sim.hash()}`;
  requestAnimationFrame(frame);
}
drawLand();
requestAnimationFrame(frame);
