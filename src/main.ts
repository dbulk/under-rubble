import { Camera } from './camera.ts';
import { el } from './dom.ts';
import { Game } from './game.ts';
import { Touches, keyDirection } from './input.ts';
import { Loop } from './loop.ts';
import { Renderer } from './renderer.ts';
import { loadWorld, saveWorld } from './saves.ts';
import { Shell, type Content } from './shell.ts';

const HELP = `Tap earth to walk there and dig it. Tap a gap beside earth to fill it. With nothing to fill it with, you walk there. Tap a job again to cancel it. A red one can't be reached yet.

Tap yourself to build underfoot and rise.

Drag to look around, and pinch or scroll to zoom.

Keys: arrows or WASD to walk and dig, with Shift to dig a step instead of climbing it. Up builds underfoot. F finds you, + and - zoom.`;

const ZOOM = 1.25; // for each press of a key

class GameElement extends Shell {
  private game = Game.create(Date.now());
  private camera = new Camera(this.game.world);
  private following = true; // until the view is dragged away
  private readonly renderer = new Renderer();
  private readonly status = el('p', { className: 'status' });
  private readonly touches = new Touches();
  private readonly resizing = new ResizeObserver(() => { this.draw(); });
  private readonly loop = new Loop((dt) => { this.step(dt); }, () => { this.draw(); });

  constructor () {
    super('Under Rubble');
    const { canvas } = this.renderer;
    canvas.role = 'img';
    canvas.ariaLabel = 'A world of earth and caves, seen from the side';
    canvas.addEventListener('pointerdown', (event) => {
      if (event.button === 0) {
        const { x, y } = this.place(event);
        this.touches.begin(event.pointerId, x, y);
      }
    });
    canvas.addEventListener('wheel', (event) => {
      event.preventDefault();
      const { x, y } = this.place(event);
      this.zoom(Math.exp(-event.deltaY * (event.deltaMode === 0 ? 0.002 : 0.05)), x, y);
    }, { passive: false });
    this.page.prepend(canvas);
    this.page.querySelector('header')?.prepend(this.status, this.button('Find Me', () => { this.following = true; }));
  }

  protected newGame (): void {
    this.use(Game.create(Date.now()));
    this.save();
  }

  protected async findSaved (): Promise<boolean> {
    const game = Game.restore(await loadWorld());
    if (game !== undefined) {
      this.use(game);
    }
    return game !== undefined;
  }

  protected setPlaying (playing: boolean): void {
    this.touches.cancel();
    if (playing) {
      this.loop.start();
    } else {
      this.loop.stop();
    }
    if (this.state === 'paused') { // which hiding or leaving the page does too
      this.save();
    }
  }

  protected listen (signal: AbortSignal): void {
    // On the window, as a drag can leave the game
    window.addEventListener('pointermove', (event) => {
      const { x, y } = this.place(event);
      const drag = this.touches.move(event.pointerId, x, y);
      if (drag !== undefined) {
        this.following = false;
        this.camera.drag(drag.dx, drag.dy);
        this.camera.zoomAt(drag.scale, drag.x, drag.y);
      }
    }, { signal });
    window.addEventListener('pointerup', (event) => {
      if (this.touches.end(event.pointerId)) {
        const { x, y } = this.place(event);
        const place = this.camera.toWorld(x, y);
        this.sound.unlock();
        this.game.tap(Math.floor(place.x), Math.floor(place.y));
      }
    }, { signal });
    window.addEventListener('pointercancel', () => { this.touches.cancel(); }, { signal });
    this.resizing.observe(this.renderer.canvas);
    signal.addEventListener('abort', () => { this.resizing.disconnect(); });
  }

  protected keyDown (event: KeyboardEvent): void {
    const direction = keyDirection(event.code);
    if (direction !== undefined) {
      event.preventDefault(); // no scrolling
      this.following = true;
      this.game.nudge(...direction, event.shiftKey);
    } else if (event.code === 'KeyF') {
      this.following = true;
    } else if (event.code === 'KeyP') {
      this.pause();
    } else if (event.key === '+' || event.key === '=') {
      this.zoom(ZOOM);
    } else if (event.key === '-') {
      this.zoom(1 / ZOOM);
    }
  }

  protected helpContent (): Content {
    return [HELP];
  }

  protected creditsContent (): Content {
    return ['Made by Dave Bulkin\nCode under the MIT license'];
  }

  protected pauseContent (): Content {
    return this.helpContent();
  }

  private use (game: Game): void {
    this.game = game;
    this.camera = new Camera(game.world);
    this.following = true;
  }

  private save (): void {
    void saveWorld(this.game.save());
  }

  private step (dt: number): void {
    const events = this.game.step(dt);
    if (events.length > 0) {
      events.forEach((event) => { this.sound.play(event); });
      this.save(); // every time, as there may be no warning before the page goes
    }
  }

  private draw (): void {
    const { game, camera } = this;
    if (this.following) {
      const { x, y } = game.position;
      camera.center(x + 0.5, y + 0.5);
    }
    this.renderer.draw(game, camera);
    const status = `Earth: ${game.earth}`;
    if (this.status.textContent !== status) {
      this.status.textContent = status;
    }
  }

  private zoom (factor: number, x = this.camera.width / 2, y = this.camera.height / 2): void {
    this.camera.zoomAt(factor, x, y);
  }

  /** Where on the canvas it happened */
  private place ({ clientX, clientY }: MouseEvent): { x: number, y: number } {
    const { left, top } = this.renderer.canvas.getBoundingClientRect();
    return { x: clientX - left, y: clientY - top };
  }
}

customElements.define('under-rubble', GameElement);
