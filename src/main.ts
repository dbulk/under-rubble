import { Bar } from './bar.ts';
import { bench } from './bench.ts';
import { Camera } from './camera.ts';
import { el, reducedMotion } from './dom.ts';
import { HEALTH } from './falls.ts';
import { Game } from './game.ts';
import { Touches, keyDirection } from './input.ts';
import { ITEMS } from './items.ts';
import { Loop } from './loop.ts';
import { Pulse } from './pulse.ts';
import { Renderer } from './renderer.ts';
import { loadWorld, saveWorld } from './saves.ts';
import { Shell, type Content } from './shell.ts';

const HELP = `A relic is buried in the granite at the bottom, not far from under where you start. Bring it up to the surface.

Once you are deep and getting near it, the edges of the view pulse with its blue-green light, and a soft chime sounds. The closer you are, the brighter, quicker and louder they are.

Tap the ground or a tree to walk there and dig it. Tap anywhere open to walk there. Tap something deeper and the way to it is marked, and dug through whatever your pickaxe can manage, but never through what you built. Tap a job again, or anywhere marked on the way to it, to cancel it. A red one can't be reached yet.

Choose something along the bottom to build with, and tap a gap beside something solid to fill it. Tap yourself to build underfoot and rise. Choose Hands to stop building. Tap a ladder or torch to take it down. To climb, tap where you want to go.

Start with wood from a tree. Make turns it into ladders, which you can climb, and a pickaxe, which stone needs. Better pickaxes dig harder things, faster. It's dark further down, and wood and coal make torches. New trees come up slowly on open earth under the sky.

Falling more than four tiles hurts, and more the further it is. A ladder on the way down ends the fall there, so only the tiles above it count, and deep water breaks a fall of any height. Health comes back with time. With none left you wake at the surface with everything you had, and your jobs are forgotten. The way taken only includes a fall that hurts when there's no other: something to dig is dug around to where that can be done, though never through what you built. If you wake with the relic, take it back down to where you fell before bringing it up.

Some caves have water in them. It falls and spreads when you dig into it. Wading is slow, but you can't drown, and you can build in it to hold it back.

Lurkers live in the dark underground. Watch for their eyes, and listen for a growl when one is coming. They hurt when they touch you, but keep out of the light, so torches along your way keep them off. Tap one that is close to drive it away for a while.

Day turns to night and back every ten minutes of play. It's dark outside at night, so torches help up there too.

Drag to look around, and pinch or scroll to zoom.

Keys: arrows or WASD to walk, climb and dig, with Shift to dig a step or a ladder instead of climbing it. Up cuts a tree, or builds underfoot with what you chose. A key toward a lurker that is close drives it off. 1 is Hands, and 2 onward what you build with. E opens Make, F finds you, + and - zoom.`;

const ZOOM = 1.25; // for each press of a key
const NOTE = 4; // seconds that a message shows
const AGAIN = 60; // seconds before saying again what to do about a creature
const GROWL = 8; // seconds from one to the next, at least
const FLASH = 0.8; // seconds that an injury shows

class GameElement extends Shell {
  private game = Game.create(Date.now());
  private camera = new Camera(this.game.world);
  private following = true; // until the view is dragged away
  private readonly renderer = new Renderer();
  private readonly pulse = new Pulse(); // of the sign of the relic
  private readonly bar = new Bar((item) => { this.game.holding = item; });
  private readonly note = el('p', { className: 'note', role: 'status', hidden: true });
  private noteLeft = 0; // seconds
  private readonly health = el('p', { className: 'health', hidden: true }); // not announced as it changes
  private hurtLeft = 0; // seconds
  private warned = -AGAIN; // when, by the game's clock
  private growled = -GROWL;
  private readonly touches = new Touches();
  private readonly resizing = new ResizeObserver(() => { this.draw(); });
  private readonly loop = new Loop((dt) => { this.step(dt); }, (elapsed) => { this.fade(elapsed); this.beat(elapsed); this.draw(); });

  constructor () {
    super('Under Rubble');
    const { canvas } = this.renderer;
    canvas.role = 'img';
    canvas.ariaLabel = 'A world of earth, stone and caves, seen from the side';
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
    this.page.append(this.health, this.note, this.bar.element);
    this.page.querySelector('header')?.prepend(this.button('Make', () => { this.openBench(); }), this.button('Find Me', () => { this.following = true; }));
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
        const [column, row] = [Math.floor(place.x), Math.floor(place.y)];
        this.game.tap(column, row);
        this.explain(column, row, this.game.jobs.some((job) => job.kind === 'dig' && job.x === column && job.y === row));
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
      const [dx, dy] = direction;
      const { game } = this;
      game.nudge(dx, dy, event.shiftKey);
      this.explain(game.x + dx, game.y + dy, game.jobs.length === 0);
      const empty = game.driving === undefined && (game.holding === undefined || game.carried[game.holding] === 0);
      if (dy < 0 && empty && game.jobs.length === 0 && game.world.stands(game.x, game.y) && !game.world.solid(game.x, game.y - 1)) {
        this.say('Choose something you have to build up with');
      }
    } else if (event.code === 'KeyE') {
      this.openBench();
    } else if (event.code === 'KeyF') {
      this.following = true;
    } else if (/^Digit[1-9]$/.test(event.code)) {
      this.bar.choose(Number(event.code.slice(-1)) - 1);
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

  private openBench (): void {
    if (this.state === 'playing') {
      this.interrupt('Make', [bench(this.game, (recipe) => {
        this.game.make(recipe);
        this.sound.play('placed');
        this.save();
      })], 'Done');
    }
  }

  /** Says what it would take to dig there, if it's too hard and that was asked for */
  private explain (x: number, y: number, asked: boolean): void {
    const pick = this.game.missing(x, y);
    if (asked && pick !== undefined) {
      this.say(`You need a better tool for that: ${ITEMS[pick].label.toLowerCase()}`);
    }
  }

  private say (text: string, seconds = NOTE): void {
    this.note.textContent = text;
    this.note.hidden = false;
    this.noteLeft = seconds;
  }

  private fade (elapsed: number): void {
    this.hurtLeft = Math.max(0, this.hurtLeft - elapsed);
    if (this.noteLeft > 0) {
      this.noteLeft -= elapsed;
      this.note.hidden = this.noteLeft <= 0;
    }
  }

  private beat (elapsed: number): void {
    const { hint } = this.game;
    if (this.pulse.advance(elapsed, hint)) {
      this.sound.chime(hint);
    }
  }

  private use (game: Game): void {
    this.game = game;
    this.noteLeft = 0;
    this.note.hidden = true;
    this.hurtLeft = 0;
    this.warned = -AGAIN;
    this.growled = -GROWL;
    this.camera = new Camera(game.world);
    this.following = true;
  }

  private save (): void {
    void saveWorld(this.game.save());
  }

  private step (dt: number): void {
    const { clock } = this.game;
    const happened = this.game.step(dt);
    if (happened.includes('stirs') && clock - this.growled >= GROWL) {
      this.growled = clock;
      this.sound.play('stirs');
    }
    const events = happened.filter((event) => event !== 'stirs');
    if (events.includes('lost')) {
      this.say('There\'s no way there yet');
    }
    if (events.includes('found')) {
      this.say('You have the relic! Take it up to the surface');
    }
    if (events.includes('hurt')) {
      this.hurtLeft = FLASH;
      this.say('That fall hurt');
    }
    if (events.includes('bitten')) {
      this.hurtLeft = FLASH;
      if (clock - this.warned >= AGAIN) {
        this.warned = clock;
        this.say('A lurker hurt you! Tap it to drive it off, or light a torch');
      }
    }
    if (events.includes('woke')) {
      this.following = true;
      const relic = this.game.relicRow > 0 ? '. Take the relic back down to where you fell, then bring it up' : '';
      this.say(`You were knocked out, and woke at the surface with everything you had${relic}`, relic === '' ? NOTE : 2 * NOTE);
    }
    if (events.length > 0) {
      events.forEach((event) => { this.sound.play(event); });
      this.save(); // every time, as there may be no warning before the page goes
      if (events.includes('won')) {
        this.interrupt('You Did It', ['You brought the relic up to the surface. The world is still yours to dig.'], 'Keep Digging');
      }
    }
  }

  private draw (): void {
    const { game, camera } = this;
    if (this.following) {
      const { x, y } = game.position;
      camera.center(x + 0.5, y + 0.5);
    }
    this.renderer.draw(game, camera, reducedMotion() ? 0.7 : this.pulse.level, this.hurtLeft / FLASH);
    this.bar.show(game);
    this.showHealth();
  }

  /** Only while some is missing */
  private showHealth (): void {
    const { health } = this.game;
    const text = `Health ${health} of ${HEALTH}`;
    if (this.health.textContent !== text) {
      this.health.textContent = text;
      this.health.hidden = health === HEALTH;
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
