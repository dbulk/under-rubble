// Stands in for a browser, for testing elements in node. Import it before anything that needs one.
import { JSDOM } from 'jsdom';

const { window } = new JSDOM('', { url: 'https://example.com' });

const FRAME = 1 / 60;
let now = 0; // ms
let waiting = new Map<number, FrameRequestCallback>();
let requests = 0;

/** Lets time pass, a frame at a time */
export function wait (seconds: number): void {
  for (let left = seconds; left > 0; left -= FRAME) {
    now += FRAME * 1000;
    const callbacks = [...waiting.values()];
    waiting = new Map();
    callbacks.forEach((callback) => { callback(now); });
  }
}

/** Whether anything is waiting to draw */
export const isRunning = (): boolean => waiting.size > 0;

/** Lets promises settle */
export const settle = (): Promise<void> => new Promise((resolve) => { setImmediate(resolve); });

export function press (key: string, code = key, target: EventTarget = document.body): void {
  for (const type of ['keydown', 'keyup']) {
    target.dispatchEvent(new KeyboardEvent(type, { key, code, bubbles: true, composed: true, cancelable: true }));
  }
}

/** What the player sees of the game */
export function look (element: HTMLElement): { title: string, text: string, click: (label: string) => void } {
  const root = element.shadowRoot as ShadowRoot;
  // The dialog, or the start screen, or what's open inside that
  const panel = root.querySelector('dialog[open], .sub') ?? root.querySelector('.start:not([hidden])');
  const heading = panel?.querySelector('h1, h2');
  return {
    title: heading?.ariaLabel ?? heading?.getAttribute('aria-label') ?? heading?.textContent ?? '',
    text: panel?.textContent ?? '',
    click (label) {
      const button = [...root.querySelectorAll('button')].find(({ textContent }) => textContent === label);
      if (button === undefined) {
        throw new Error(`There's no button ${label}`);
      }
      button.click();
    }
  };
}

/** Takes any call and has any property, for what jsdom can't draw or play */
const anything = (props: object = {}): object => new Proxy(Object.assign(() => {}, props), {
  get: (target, key) => key in target ? Reflect.get(target, key) : key === Symbol.toPrimitive ? () => 0 : anything(),
  set: () => true,
  apply: () => anything()
});

let audio = 'none';
/** What the game last did with its audio */
export const audioState = (): string => audio;
class FakeAudio {
  readonly currentTime = 0;
  readonly sampleRate = 100;
  readonly destination = {};
  async resume (): Promise<void> { audio = 'running'; }
  async suspend (): Promise<void> { audio = 'suspended'; }
  async close (): Promise<void> { audio = 'closed'; }
}
const FakeNode = function (): object { return anything(); };

Object.assign(window.HTMLDialogElement.prototype, {
  show (this: HTMLDialogElement) { this.open = true; },
  close (this: HTMLDialogElement) { this.open = false; }
});
Object.assign(window.HTMLCanvasElement.prototype, {
  getContext (this: HTMLCanvasElement) { return anything({ canvas: this }); }
});
Object.assign(window.HTMLImageElement.prototype, { decode: () => Promise.resolve() });
performance.now = () => now;

const { document, customElements, localStorage, HTMLElement, HTMLButtonElement, Image, Event, KeyboardEvent, MouseEvent, AbortController } = window;
for (const [name, value] of Object.entries({
  window, document, customElements, localStorage, HTMLElement, HTMLButtonElement, Image, Event, KeyboardEvent, MouseEvent, AbortController,
  matchMedia: () => Object.assign(new window.EventTarget(), { matches: false }),
  ResizeObserver: class { observe (): void {} disconnect (): void {} },
  AudioContext: FakeAudio,
  Path2D: FakeNode,
  DOMMatrix: FakeNode,
  OscillatorNode: FakeNode,
  GainNode: FakeNode,
  AudioBuffer: class { getChannelData (): number[] { return []; } },
  AudioBufferSourceNode: FakeNode,
  BiquadFilterNode: FakeNode,
  requestAnimationFrame: (callback: FrameRequestCallback) => {
    waiting.set(++requests, callback);
    return requests;
  },
  cancelAnimationFrame: (request: number) => { waiting.delete(request); }
})) {
  Object.defineProperty(globalThis, name, { value, configurable: true, writable: true }); // node has some of these, read-only
}
