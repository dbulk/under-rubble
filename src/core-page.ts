import wasm from 'core.wasm';
import { ROLES, CARRIED, CHUNK, GATHERED, ORDERS, RECIPES, SOLIDS, TICKS_PER_SECOND, labLine, readCrowd, readEveryone, type Crowd, type Need, type Order, type OrderKind, type Person, type Pile, type Point, type Room } from './core.ts';
import { readShares, split, writeShares, type Shares } from './crowd.ts';
import type { News, Reply, Request } from './core-worker.ts';
import { holds, keyOf, type Area, type Piece } from './watch.ts';
import { readScenario, writeScenario, type Scenario } from './scenario.ts';
import { OrderForm } from './order-form.ts';
import { icon } from './icons.ts';
import { lightIn } from './light.ts';
import { MinerPanel } from './miner-panel.ts';
import { PeoplePanel } from './people-panel.ts';
import { SHOWS, drawPlan } from './plan.ts';
import { REFUSED, drawPreview, whyNot } from './preview.ts';
import { ChestPanel, FoodPanel, SocietyPanel } from './slots.ts';
import { covers, drawPile, drawThing, isOpen } from './things.ts';
import { TILE_COLORS, colorOf } from './tile-colors.ts';

const [SMALLEST, LARGEST] = [2, 64]; // pixels a tile
const SPEEDS = [1, 2, 5, 20, Infinity]; // times
const GLIDE = 250; // ms or so for the view to catch up with someone it follows
const BRIEFLY = 4000; // ms
const STILL = 4; // pixels the pointer can move and still be clicking
const NEED_COLORS: Readonly<Record<Need, string>> = { tiredness: 'rgb(40 50 120 / 0.6)', hunger: 'rgb(170 30 30 / 0.6)' };

const canvas = document.querySelector('canvas')!;
const message = document.querySelector<HTMLOutputElement>('#message')!;
const tickText = document.querySelector<HTMLOutputElement>('#tick')!;
const pointerText = document.querySelector<HTMLOutputElement>('#pointer')!;
const nearText = document.querySelector<HTMLOutputElement>('#near')!;
const hashText = document.querySelector<HTMLOutputElement>('#hash')!;
const minerPanel = new MinerPanel(document.querySelector<HTMLElement>('#miner')!);
const peoplePanel = new PeoplePanel(document.querySelector<HTMLElement>('#people')!, change => { ask({ type: 'roles', ...change }); }, () => camera);
const panelButton = document.querySelector<HTMLButtonElement>('#panel')!;
const chestPanel = new ChestPanel(document.querySelector<HTMLElement>('#chest')!);
const societyPanel = new SocietyPanel(document.querySelector<HTMLElement>('#society')!);
const foodPanel = new FoodPanel(document.querySelector<HTMLElement>('#food')!);
const chosenInput = document.querySelector<HTMLInputElement>('#chosen')!;
const followButton = document.querySelector<HTMLButtonElement>('#follow')!;
const copyButton = document.querySelector<HTMLButtonElement>('#copy')!;
const pauseButton = document.querySelector<HTMLButtonElement>('#pause')!;
const stepButton = document.querySelector<HTMLButtonElement>('#step')!;
const speedButtons = document.querySelector<HTMLElement>('#speeds')!;
const runMenu = document.querySelector<HTMLElement>('#run-menu')!;
const notice = document.querySelector<HTMLElement>('#notice')!;
const keepingText = document.querySelector<HTMLOutputElement>('#keeping')!;
const startForm = document.querySelector<HTMLFormElement>('#start')!;
const runText = document.querySelector<HTMLOutputElement>('#run')!;
const saveButton = document.querySelector<HTMLButtonElement>('#save')!;
const fileInput = document.querySelector<HTMLInputElement>('#file')!;
const seedInput = document.querySelector<HTMLInputElement>('[name=seed]')!;
const minersInput = document.querySelector<HTMLInputElement>('[name=miners]')!;
const shareInputs = ROLES.map(role => ({ role, input: document.querySelector<HTMLInputElement>(`[name=share-${role}]`)! }));
const splitText = document.querySelector<HTMLOutputElement>('#split')!;
const context = canvas.getContext('2d')!;
let worker: Worker; // a new one for each run
const ask = (request: Request): void => { worker.postMessage(request); };

/** Only the chunks on screen, as the worker counts on the rest being thrown away */
const chunks = new Map<string, Piece & { picture?: OffscreenCanvas }>(); // painted when next drawn, if there's none
let area: Area = { left: 0, top: 0, wide: 0, tall: 0 };
const camera = { x: 0, y: 0, zoom: 12 }; // the tile in the middle, and pixels a tile
let news: News | undefined;
let crowd: Crowd = { people: [], chest: undefined }; // on screen, or nearly
let heard = 0; // when the last tick came
let hash: News['hash'];
const asked = new URLSearchParams(location.search);
let seed = BigInt(asked.get('seed') ?? 1);
let miners = Number(asked.get('miners') ?? 0);
let shares = readShares(asked.get('roles')); // of a new crowd, for each role
let chosen = 1; // whose orders are being given
let orders: Order[] = []; // every one given, which with the seed is all it takes to run it again
let scenario: Scenario | undefined; // that's being played, or was
let paused = false;
let alive = true; // someone is, as of the last news of food
let speed = 1;
let following = false; // the chosen miner, with the view
let drawn = 0; // when the last frame was
let drawing = false; // which waits to know where to look
let telling: ReturnType<typeof setTimeout> | undefined; // until it goes by itself
let begun = false; // that there's a frame to come

function paint ({ x, y, front, back }: Piece): OffscreenCanvas {
  const lit = lightIn(x, y, chunks);
  const picture = new OffscreenCanvas(CHUNK, CHUNK);
  const tiles = picture.getContext('2d')!;
  const image = tiles.createImageData(CHUNK, CHUNK);
  for (let i = 0; i < front.length; i++) image.data.set([...colorOf(front[i], back[i], lit[i]), 255], i * 4);
  tiles.putImageData(image, 0, 0);
  return picture;
}

function hear (data: Reply): void {
  if (data.type === 'failed') {
    message.textContent = data.why;
    message.hidden = false;
    return;
  }
  if (data.type === 'found') {
    camera.x = data.at.x + 0.5;
    camera.y = data.at.y + 0.5;
    message.hidden ||= !drawing;
    drawing = true;
    if (!begun) requestAnimationFrame(frame);
    begun = true;
    return;
  }
  if (data.type === 'opened') {
    ({ seed, miners } = data.about);
    showAbout();
    if (data.kept) tell('Carrying on from when it was last open.', BRIEFLY);
    if (data.refused) tell('The world that was kept is damaged or from another version, so this is a new one.');
    return;
  }
  if (data.type === 'refused') {
    tell(`The ${data.order.kind} order was refused: ${whyNot(data.why, data.order)}`, BRIEFLY);
    return;
  }
  if (data.type === 'keeping') {
    keepingText.textContent = data.why === undefined ? '' : 'Not being kept in the browser';
    keepingText.title = data.why ?? '';
    return;
  }
  if (data.type === 'kept') {
    download(data.tick, data.hash);
    return;
  }
  if (data.type === 'ended') {
    pause(true);
    tell(verdict(data));
    return;
  }
  if (data.tick !== news?.tick) heard = performance.now();
  news = data;
  crowd = readCrowd(data.crowd);
  for (const order of data.orders) orders.push(order); // which can be too many to spread
  hash = data.hash ?? hash;
  if (data.everyone) {
    const soon = new Map(data.everyone.soon.map(({ person, role }) => [person, role]));
    peoplePanel.show(readEveryone(data.everyone.numbers).map(person => ({ ...person, role: soon.get(person.number) ?? person.role })));
  }
  if (data.society) societyPanel.show(data.society);
  if (data.food) {
    foodPanel.show(data.food);
    if (data.food.people === 0 && alive) tell('Everyone has died, and the colony with them. Start again from the Run menu.');
    alive = data.food.people > 0;
  }
  for (const piece of data.pieces) {
    if (!holds(area, piece)) continue;
    chunks.set(keyOf(piece.x, piece.y), piece);
    for (let y = piece.y - 1; y <= piece.y + 1; y++) { // light goes from one to the next
      for (let x = piece.x - 1; x <= piece.x + 1; x++) delete chunks.get(keyOf(x, y))?.picture;
    }
  }
}

/** Over the world, until it's closed, or for so many ms */
function tell (text: string, lasts?: number): void {
  clearTimeout(telling);
  runText.textContent = text;
  notice.hidden = text === '';
  if (lasts !== undefined) telling = setTimeout(() => { tell(''); }, lasts);
}

/** What to say at the end of a scenario */
function verdict ({ tick, hash, changed }: Extract<Reply, { type: 'ended' }>): string {
  const came = `It came to ${hash} at tick ${tick}`;
  const rest = changed ? ', but was given other orders too.'
    : scenario?.hash === undefined ? '.'
      : scenario.hash === hash ? ', the same as when it was saved.'
        : `, and not ${scenario.hash} as when it was saved. The rules may have changed since.`;
  return `${came}${rest} Play carries on from here.`;
}

/** The place in the world, in tiles, under one on the page */
function toWorld (x: number, y: number): Point {
  return { x: camera.x + (x - canvas.clientWidth / 2) / camera.zoom, y: camera.y + (y - canvas.clientHeight / 2) / camera.zoom };
}

function tileAt (x: number, y: number): Point {
  const place = toWorld(x, y);
  return { x: Math.floor(place.x), y: Math.floor(place.y) };
}

function watchScreen (): void {
  const first = toWorld(0, 0);
  const last = toWorld(canvas.clientWidth, canvas.clientHeight);
  // With a tile to spare, as someone moving into view is still listed where they came from
  const left = Math.floor((first.x - 1) / CHUNK);
  const top = Math.floor((first.y - 1) / CHUNK);
  const wide = Math.ceil((last.x + 1) / CHUNK) - left;
  const tall = Math.ceil((last.y + 1) / CHUNK) - top;
  if (left === area.left && top === area.top && wide === area.wide && tall === area.tall) return;
  area = { left, top, wide, tall };
  for (const [key, chunk] of chunks) {
    if (!holds(area, chunk)) chunks.delete(key);
  }
  ask({ type: 'watch', area });
}

/** How far through what they're doing someone is by now. Nothing changes between ticks, so the part of one gone
 * by since can be filled in. */
function progress ({ part, lasts }: Person, time: number): number {
  // At full speed there's no telling how long a tick takes
  const since = speed === Infinity ? 0 : Math.min(1, Math.max(0, time - heard) / 1000 * TICKS_PER_SECOND * speed);
  return lasts === 0 ? 0 : Math.min(1, part + since / lasts);
}

/** The top left corner of someone, who may be between tiles */
function corner (person: Person, time: number): Point {
  const { doing, at, to } = person;
  const moved = doing === 'moving' ? progress(person, time) : 0;
  return { x: at.x + (to.x - at.x) * moved, y: at.y + (to.y - at.y) * moved };
}

/** Moves the view towards the chosen miner, smoothly, as they go a tile at a time and turn often */
function followChosen (time: number, passed: number): void {
  if (!following || news?.chosen.number !== chosen || !news.chosen.person) return;
  const { x, y } = corner(news.chosen.person, time);
  const [right, down] = [x + 0.5 - camera.x, y + 0.5 - camera.y];
  const outside = Math.abs(right) * camera.zoom > canvas.clientWidth / 2 || Math.abs(down) * camera.zoom > canvas.clientHeight / 2;
  // Sooner when they're faster, and at once from out of sight or at full speed
  const part = outside || speed === Infinity ? 1 : 1 - Math.exp(-passed * Math.sqrt(speed) / GLIDE);
  camera.x += right * part;
  camera.y += down * part;
}

function frame (time: number): void {
  requestAnimationFrame(frame);
  const passed = time - drawn;
  drawn = time;
  if (!drawing) return; // another run is starting
  const width = Math.round(canvas.clientWidth * devicePixelRatio);
  const height = Math.round(canvas.clientHeight * devicePixelRatio);
  if (canvas.width !== width || canvas.height !== height) {
    canvas.width = width;
    canvas.height = height;
  }
  followChosen(time, passed);
  watchScreen();

  const scale = camera.zoom * devicePixelRatio;
  const across = (x: number) => Math.round((x - camera.x) * scale + width / 2);
  const down = (y: number) => Math.round((y - camera.y) * scale + height / 2);
  // From edge to edge in whole pixels, so there are no gaps between neighbours
  const box = (x: number, y: number, size: number) => [across(x), down(y), across(x + size) - across(x), down(y + size) - down(y)] as const;
  context.clearRect(0, 0, width, height);
  context.imageSmoothingEnabled = false;
  for (const chunk of chunks.values()) {
    chunk.picture ??= paint(chunk);
    context.drawImage(chunk.picture, ...box(chunk.x * CHUNK, chunk.y * CHUNK, CHUNK));
  }

  // After all of the land, as one can reach into the next chunk
  for (const { things } of chunks.values()) {
    for (const thing of things) drawThing(context, across, down, thing, thing.what === 'door' && isOpen(thing, crowd.people));
  }
  for (const { piles } of chunks.values()) {
    for (const pile of piles) drawPile(context, across, down, pile);
  }
  if (crowd.chest) {
    const { at, holding } = crowd.chest;
    context.fillStyle = holding > 0 ? '#e0803a' : '#8a5a34';
    context.fillRect(...box(at.x, at.y, 1));
  }
  for (const person of crowd.people) {
    if (person.doing !== 'digging') continue;
    context.fillStyle = `rgb(255 255 255 / ${progress(person, time) * 0.6})`;
    context.fillRect(...box(person.to.x, person.to.y, 1));
  }
  // The chosen one last, so that nobody hides them
  let mine: Person | undefined;
  const drawPerson = (person: Person, color: string) => {
    const { x, y } = corner(person, time);
    context.fillStyle = color;
    if (person.doing === 'sleeping') { // lying down, along a bed if they're in one
      const inBed = [...chunks.values()].some(({ things }) => things.some(thing => thing.what === 'bed' && covers(thing, person.at)));
      const [left, top, wide, high] = inBed ? [x + 0.15, y + 0.2, 1.6, 0.35] : [x, y + 0.6, 1, 0.4];
      context.fillRect(across(left), down(top), across(left + wide) - across(left), down(top + high) - down(top));
      return;
    }
    context.fillRect(...box(x, y, 1));
    const [need, much] = (Object.entries(person.needs) as [Need, number][]).reduce((most, each) => each[1] > most[1] ? each : most);
    const worst = Math.min(100, much);
    if (worst >= SHOWS) { // darker from the bottom up, all the way when they have to see to it
      const high = 0.7 * (worst - SHOWS) / (100 - SHOWS);
      context.fillStyle = NEED_COLORS[need];
      context.fillRect(across(x), down(y + 1 - high), across(x + 1) - across(x), down(y + 1) - down(y + 1 - high));
    }
    if (person.tool === 'hands') return;
    context.fillStyle = `rgb(${TILE_COLORS[person.tool].join(' ')})`; // what their pickaxe is made of
    context.fillRect(...box(x + 0.5, y, 0.5));
  };
  for (const person of crowd.people) {
    if (person.number === chosen) mine = person;
    else if (!peoplePanel.chosen.has(person.number)) drawPerson(person, '#ffc933');
  }
  for (const person of crowd.people) { // over the rest, as many can be in one tile
    if (person.number !== chosen && peoplePanel.chosen.has(person.number)) drawPerson(person, '#5fd7ff');
  }
  const about = news?.chosen.number === chosen ? news.chosen : undefined; // and not whoever was before
  if (about?.person && about.plan) drawPlan(context, { across, down, scale }, about.person, corner(about.person, time), about.plan);
  if (mine) drawPerson(mine, '#ff5fa2');

  // Every frame, as the world can move under a mouse that doesn't
  const over = pointer && tileAt(pointer.x, pointer.y);
  const aiming = orderForm.point(over);
  if (over?.x !== pointedAt.x || over?.y !== pointedAt.y) {
    pointedAt = { x: over?.x, y: over?.y };
    ask({ type: 'point', at: over });
  }
  const held = orderForm.aimed();
  const aim = held && { person: chosen, ...held };
  const key = JSON.stringify(aim);
  if (key !== aimedAt) {
    aimedAt = key;
    ask({ type: 'aim', order: aim });
  }
  // What the worker last said, which can be a frame or two behind the mouse
  const told = aim && news?.aimed?.order.kind === aim.kind ? news.aimed : undefined;
  orderForm.warn(told?.refused && `Can't be done: ${whyNot(told.refused, told.order)}`);
  const room = over && news?.room?.tiles.some(({ x, y }) => x === over.x && y === over.y) ? news.room : undefined;
  context.fillStyle = 'rgb(255 255 255 / 0.2)';
  for (const { x, y } of room?.tiles ?? []) context.fillRect(...box(x, y, 1));
  if (aim?.size) drawPreview(context, { across, down, scale }, aim, told);
  else if (over) markTile(box(over.x, over.y, 1), told?.refused ? REFUSED : aiming ? '#ffc933' : '#ffffff');

  const tick = news?.tick ?? 0;
  say(tickText, `Tick ${tick}${scenario && tick < scenario.ticks ? ` of ${scenario.ticks}` : ''}`);
  say(nearText, `Miners around here: ${crowd.people.length}${resting()}`);
  say(pointerText, `Pointer: ${over ? `${over.x}, ${over.y}${pilesAt(over).map(({ what, count }) => `, ${count} ${what}`).join('')}` : '-'}${room ? `, in ${describeRoom(room)}` : ''}`);
  say(hashText, hash ? `${hash.value} at tick ${hash.tick}` : '');
  if (about) minerPanel.show(about);
  if (news) chestPanel.show(news.chest);
}

function pilesAt ({ x, y }: Point): Pile[] {
  return chunks.get(keyOf(Math.floor(x / CHUNK), Math.floor(y / CHUNK)))?.piles.filter(pile => pile.x === x && pile.y === y) ?? [];
}

function resting (): string {
  const asleep = crowd.people.filter(({ doing }) => doing === 'sleeping').length;
  const eating = crowd.people.filter(({ doing }) => doing === 'eating').length;
  const tired = crowd.people.filter(({ doing, needs }) => doing !== 'sleeping' && needs.tiredness >= SHOWS).length;
  const hungry = crowd.people.filter(({ doing, needs }) => doing !== 'eating' && needs.hunger >= SHOWS).length;
  return `${tired ? `, ${tired} tired` : ''}${asleep ? `, ${asleep} asleep` : ''}${hungry ? `, ${hungry} hungry` : ''}${eating ? `, ${eating} eating` : ''}`;
}

const some = (count: number, one: string, many = `${one}s`): string => `${count} ${count === 1 ? one : many}`;
function describeRoom ({ tiles, doors, hatches, beds, torches }: Room): string {
  return `a room of ${some(tiles.length, 'tile')} with ${[...doors ? [some(doors, 'door')] : [], ...hatches ? [some(hatches, 'hatch', 'hatches')] : [], ...beds ? [some(beds, 'bed')] : [], ...torches ? [some(torches, 'torch', 'torches')] : []].join(', ')}`;
}

/** Around the outside, so that even a small tile can still be seen, with a dark edge to show up on any color */
function markTile ([x, y, wide, tall]: readonly [number, number, number, number], color: string): void {
  const line = Math.max(1, Math.round(1.5 * devicePixelRatio));
  for (const [out, stroke] of [[line * 1.5, '#17130f'], [line / 2, color]] as const) {
    context.lineWidth = line;
    context.strokeStyle = stroke;
    context.strokeRect(x - out, y - out, wide + out * 2, tall + out * 2);
  }
}

/** Only when it's different, so that it can be selected */
function say (output: HTMLOutputElement, text: string): void {
  if (output.textContent !== text) output.textContent = text;
}

const menuOpen = (): boolean => document.querySelector(':popover-open') !== null;

let press: { readonly id: number, readonly x: number, readonly y: number, dragging: boolean } | undefined;
canvas.addEventListener('pointerdown', event => {
  if (press !== undefined || event.button !== 0 || menuOpen()) return; // a click outside a menu only closes it
  press = { id: event.pointerId, x: event.offsetX, y: event.offsetY, dragging: false };
  canvas.setPointerCapture(event.pointerId);
});
let last: Point = { x: 0, y: 0 };
let pointedAt: Partial<Point> = {}; // which the worker was told of
let aimedAt: string | undefined; // the order that the worker was told is held, as text
let pointer: Point | undefined; // where it is on the canvas
canvas.addEventListener('pointermove', event => {
  const here = { x: event.offsetX, y: event.offsetY };
  pointer = here;
  if (press?.id === event.pointerId) {
    if (!press.dragging && Math.hypot(here.x - press.x, here.y - press.y) > STILL) {
      press.dragging = true;
      follow(false);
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
  if (!press.dragging) click(toWorld(press.x, press.y));
  press = undefined;
});
canvas.addEventListener('pointercancel', event => {
  if (press?.id === event.pointerId) press = undefined;
});

canvas.addEventListener('pointerleave', () => { pointer = undefined; });

const order = (kind: OrderKind, { x, y }: Point): void => {
  ask({ type: 'order', person: chosen, kind, x: Math.floor(x), y: Math.floor(y) });
};

const orderForm = new OrderForm(document.querySelector<HTMLElement>('#orders')!, ORDERS, wanted => {
  ask({ type: 'order', person: chosen, ...wanted });
}, { give: CARRIED, place: CARRIED, gather: GATHERED, make: RECIPES, wall: SOLIDS, build: SOLIDS, home: SOLIDS, house: SOLIDS }, {
  build: { build: 'room', home: 'home', house: 'house', field: 'field' },
  steps: { walk: 'walk', dig: 'dig', pick: 'pick up', place: 'place', wall: 'wall', make: 'make', fetch: 'fetch', unload: 'unload' },
  test: { give: 'give', join: 'join' }
});

function choose (number: number): void {
  chosen = number;
  ask({ type: 'choose', person: number });
}

function click (place: Point): void {
  if (orderForm.click({ x: Math.floor(place.x), y: Math.floor(place.y) })) return;
  const now = performance.now();
  const under = crowd.people.filter(person => {
    const { x, y } = corner(person, now);
    return place.x >= x && place.x < x + 1 && place.y >= y && place.y < y + 1;
  });
  if (under.length > 0) { // clicking again goes through those in the same place
    choose(under[(under.findIndex(({ number }) => number === chosen) + 1) % under.length].number);
    chosenInput.value = String(chosen);
    return;
  }
  const [x, y] = [Math.floor(place.x), Math.floor(place.y)];
  const [chunkX, chunkY] = [Math.floor(x / CHUNK), Math.floor(y / CHUNK)];
  const chunk = chunks.get(keyOf(chunkX, chunkY));
  if (chunk === undefined) return; // it isn't there to be seen yet
  const open = chunk.front[(y - chunkY * CHUNK) * CHUNK + x - chunkX * CHUNK] === 0;
  order(pilesAt({ x, y }).length > 0 ? 'pick' : open ? 'walk' : 'dig', place);
}

canvas.addEventListener('wheel', event => {
  event.preventDefault();
  const pixels = event.deltaY * (event.deltaMode === WheelEvent.DOM_DELTA_PIXEL ? 1 : 30);
  const before = toWorld(event.offsetX, event.offsetY);
  camera.zoom = Math.min(LARGEST, Math.max(SMALLEST, camera.zoom * Math.exp(-pixels / 500)));
  if (following) return; // so the middle stays
  const after = toWorld(event.offsetX, event.offsetY);
  camera.x += before.x - after.x; // what's under the pointer stays there
  camera.y += before.y - after.y;
}, { passive: false });

const COPY = copyButton.textContent;
async function copyRun (): Promise<void> {
  if (news === undefined) return;
  const line = labLine(seed, news.tick, orders);
  try {
    await navigator.clipboard.writeText(line);
    copyButton.textContent = 'Copied';
    setTimeout(() => { copyButton.textContent = COPY; }, 2000);
  } catch { // it needs permission, and an address that's secure or on this machine
    prompt('Copy this:', line);
  }
}

const AT_POINTER = new Map<string, OrderKind>([['m', 'join'], ['u', 'unload']]);
function follow (on: boolean): void {
  following = on;
  followButton.setAttribute('aria-pressed', String(on));
}
const find = (): void => { ask({ type: 'find', person: chosen }); };
addEventListener('keydown', event => {
  const { key, ctrlKey, metaKey, target } = event;
  if (key === 'Escape' && (menuOpen() || orderForm.putDown())) return;
  if (target instanceof HTMLInputElement || target instanceof HTMLSelectElement) return; // they're typing
  if (key === 'Escape') order('stop', { x: 0, y: 0 });
  if (key === 'Home') find();
  if (ctrlKey || metaKey) return;
  if (key === ' ' && !(target instanceof HTMLButtonElement)) { // which it presses
    event.preventDefault(); // or it scrolls
    if (!event.repeat) pause(!paused);
  }
  if (key === '.') step();
  if (key.toLowerCase() === 'f' && !event.repeat) follow(!following);
  if (key.toLowerCase() === 'c') void copyRun();
  const kind = AT_POINTER.get(key.toLowerCase());
  if (kind !== undefined && pointer !== undefined) order(kind, toWorld(pointer.x, pointer.y));
});

document.querySelector('#find')!.addEventListener('click', find);
panelButton.addEventListener('click', () => {
  const folded = document.body.classList.toggle('folded');
  panelButton.setAttribute('aria-pressed', String(!folded));
});
followButton.addEventListener('click', () => { follow(!following); });
copyButton.addEventListener('click', () => { void copyRun(); });
chosenInput.addEventListener('input', () => {
  if (chosenInput.validity.valid) choose(chosenInput.valueAsNumber);
});

/** Keeps the run as a file, as it was at that tick */
function download (ticks: number, hash: string): void {
  if (ticks === 0) return; // there's no run yet
  const text = writeScenario({ seed: String(BigInt.asUintN(64, seed)), miners, ticks, hash, orders });
  const link = document.createElement('a');
  link.href = URL.createObjectURL(new Blob([text], { type: 'application/json' }));
  link.download = `under-rubble-${BigInt.asUintN(64, seed)}-${ticks}.json`;
  link.click();
  setTimeout(() => { URL.revokeObjectURL(link.href); }, 10_000); // once it has surely been read
}

async function loadFile (file: File): Promise<void> {
  let read: Scenario;
  try {
    read = readScenario(await file.text());
  } catch (error) {
    tell(`${file.name} can't be played. ${(error as Error).message}`);
    return;
  }
  scenario = read;
  seed = BigInt(read.seed);
  miners = read.miners;
  begin();
  tell(`Playing ${file.name}, to tick ${read.ticks}. Max gets there soonest.`);
}

saveButton.addEventListener('click', () => {
  runMenu.hidePopover();
  ask({ type: 'keep' });
});
document.querySelector('#dismiss')!.addEventListener('click', () => { tell(''); });
startForm.addEventListener('submit', event => {
  event.preventDefault(); // it would load the page again, which carries on with the same world
  seed = BigInt(seedInput.value);
  miners = minersInput.valueAsNumber;
  shares = sharesAsked();
  scenario = undefined;
  runMenu.hidePopover();
  begin();
});
document.querySelector('#load')!.addEventListener('click', () => { fileInput.click(); });
fileInput.addEventListener('change', () => {
  const file = fileInput.files?.[0];
  fileInput.value = ''; // so that the same one can be loaded again
  runMenu.hidePopover();
  if (file) void loadFile(file);
});

// The world waits while nobody can see it
function play (): void { ask({ type: 'play', on: !paused && !document.hidden }); }
function pause (on: boolean): void {
  paused = on;
  pauseButton.replaceChildren(icon(paused ? 'play' : 'pause')!, paused ? 'Play' : 'Pause');
  play();
}
function step (): void {
  if (!paused) pause(true);
  ask({ type: 'step' });
}
pauseButton.addEventListener('click', () => { pause(!paused); });
stepButton.prepend(icon('step')!);
stepButton.addEventListener('click', step);

function setSpeed (times: number): void {
  speed = times;
  for (const [i, button] of [...speedButtons.children].entries()) button.setAttribute('aria-pressed', String(SPEEDS[i] === speed));
  ask({ type: 'speed', times });
}
for (const times of SPEEDS) {
  const button = document.createElement('button');
  button.type = 'button';
  button.textContent = times === Infinity ? 'Max' : `${times}×`;
  button.addEventListener('click', () => { setSpeed(times); });
  speedButtons.append(button);
}

// Or the space bar would press the last button clicked, and not pause
document.addEventListener('click', ({ target, detail }) => {
  if (detail > 0 && target instanceof Element) target.closest('button')?.blur();
});

document.addEventListener('visibilitychange', play);

/** What the form says now */
function sharesAsked (): Shares {
  return Object.fromEntries(shareInputs.map(({ role, input }) => [role, input.valueAsNumber])) as Shares;
}

/** How many people that comes to */
function showSplit (): void {
  if (!startForm.checkValidity() || minersInput.valueAsNumber > 100_000) {
    splitText.textContent = '';
    return;
  }
  const roles = split(minersInput.valueAsNumber, sharesAsked());
  splitText.textContent = shareInputs.map(({ role }) => {
    const count = roles.filter(each => each === role).length;
    return count === 0 ? '' : `${count.toLocaleString()} ${role === 'none' ? 'idle' : count === 1 ? role : `${role}s`}`;
  }).filter(Boolean).join(', ');
}
startForm.addEventListener('input', showSplit);

function showAbout (): void {
  seedInput.value = String(seed);
  minersInput.value = String(miners);
  for (const { role, input } of shareInputs) input.value = String(shares[role]);
  showSplit();
}

/** Starts a run in a worker of its own: the scenario, if there is one, or a new one. When opening the page, it's the
 * one that was kept, if that's what the address asks for. */
function begin (opening = false): void {
  worker?.terminate();
  const mine = worker = new Worker(new URL('./core-worker.ts', import.meta.url), { type: 'module' });
  worker.addEventListener('message', ({ data }: MessageEvent<Reply>) => {
    if (mine === worker) hear(data); // and not what the last one had still to say
  });
  worker.addEventListener('error', event => {
    message.textContent = event.message || 'The worker could not start.';
    message.hidden = false;
  });

  chunks.clear();
  area = { left: 0, top: 0, wide: 0, tall: 0 };
  news = undefined;
  hash = undefined;
  pointedAt = {};
  aimedAt = undefined;
  crowd = readCrowd(new Int32Array(2));
  orders = [];
  peoplePanel.chosen.clear();
  peoplePanel.show([]);
  alive = true;
  drawing = false;
  keepingText.textContent = '';
  tell('');
  showAbout();
  if (!opening) history.replaceState(null, '', `?${new URLSearchParams({ seed: String(seed), miners: String(miners), roles: writeShares(shares) })}`);
  const address = new URL(wasm, location.href).href;
  if (scenario) ask({ type: 'replay', wasm: address, scenario });
  else if (opening) ask({ type: 'open', wasm: address, shares, ...asked.has('seed') || asked.has('miners') ? { seed, miners } : {} });
  else ask({ type: 'start', wasm: address, seed, miners, shares });
  choose(1);
  chosenInput.value = '1';
  setSpeed(speed);
  pause(false);
}
begin(true);
