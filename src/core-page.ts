import url from 'core.wasm';
import { CHUNK, loadCore } from './core.ts';

const [WIDE, TALL] = [16, 12]; // chunks
const [LEFT, TOP] = [-8, -2];
// By tile number: air, earth, stone, coal, copper, iron, granite, trunk, bedrock
const COLORS = [[126, 166, 196], [121, 85, 58], [112, 110, 112], [8, 8, 12], [201, 120, 62], [186, 160, 140], [78, 74, 92], [92, 62, 36], [20, 18, 22]];

const world = (await loadCore(fetch(url)))(BigInt(new URLSearchParams(location.search).get('seed') ?? 1));
const canvas = document.querySelector('canvas')!;
const output = document.querySelector('output')!;
canvas.width = WIDE * CHUNK;
canvas.height = TALL * CHUNK;
const context = canvas.getContext('2d')!;
const image = context.createImageData(CHUNK, CHUNK);

function draw (x: number, y: number): void {
  const { front, back } = world.look(x, y);
  front.forEach((tile, i) => {
    const wall = tile === 0 && back[i] !== 0; // a cave, which shows the wall behind it in the dark
    const color = COLORS[wall ? back[i] : tile].map(part => wall ? part * 0.35 : part);
    image.data.set([...color, 255], i * 4);
  });
  context.putImageData(image, (x - LEFT) * CHUNK, (y - TOP) * CHUNK);
}

canvas.addEventListener('pointerdown', event => {
  const x = LEFT * CHUNK + Math.floor(event.offsetX / canvas.clientWidth * canvas.width);
  const y = TOP * CHUNK + Math.floor(event.offsetY / canvas.clientHeight * canvas.height);
  world.set(x, y, 0, 1);
  draw(Math.floor(x / CHUNK), Math.floor(y / CHUNK));
  output.textContent = world.hash();
});

for (let y = TOP; y < TOP + TALL; y++) {
  for (let x = LEFT; x < LEFT + WIDE; x++) draw(x, y);
}
output.textContent = world.hash();
