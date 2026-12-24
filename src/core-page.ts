import url from 'core.wasm';
import { loadCore } from './core.ts';

const sim = (await loadCore(fetch(url)))(1n);
const canvas = document.querySelector('canvas')!;
const output = document.querySelector('output')!;
canvas.width = canvas.height = sim.size;
const context = canvas.getContext('2d')!;
const image = context.createImageData(sim.size, sim.size);

canvas.addEventListener('pointerdown', event => {
  sim.place(Math.floor(event.offsetX / canvas.clientWidth * sim.size), Math.floor(event.offsetY / canvas.clientHeight * sim.size));
});

function draw (): void {
  sim.tick(20);
  sim.tiles().forEach((tile, i) => image.data.set([40 + tile * 35, 30 + tile * 25, 25 + tile * 15, 255], i * 4));
  context.putImageData(image, 0, 0);
  output.textContent = sim.hash();
  requestAnimationFrame(draw);
}
draw();
