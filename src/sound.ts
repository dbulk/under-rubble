import type { GameEvent } from './game.ts';
import { load, save } from './storage.ts';

const VOLUME = 0.08;

const tones: Record<GameEvent, { pitch: number, seconds: number }> = {
  dug: { pitch: 120, seconds: 0.05 },
  placed: { pitch: 210, seconds: 0.05 },
  lost: { pitch: 80, seconds: 0.15 },
  hurt: { pitch: 60, seconds: 0.25 },
  bitten: { pitch: 95, seconds: 0.2 },
  stirs: { pitch: 45, seconds: 0.5 },
  drove: { pitch: 260, seconds: 0.12 },
  woke: { pitch: 330, seconds: 0.4 }
};

export class Sound {
  muted = load('muted') === true;
  /** Set from outside the game, from 0 to 1. Once set, it replaces the game's own on/off setting. */
  hostVolume: number | undefined;
  private context: AudioContext | undefined;

  /** Browsers only allow sound after a click or key press, so call this from one */
  unlock (): void {
    this.context ??= new AudioContext();
    this.context.resume().catch(() => { }); // closed while the browser was still holding sound back
  }

  /** Lets go of the browser's audio when the game leaves the page. The next unlock() starts it again. */
  close (): void {
    void this.context?.close();
    this.context = undefined;
  }

  toggle (): void {
    this.muted = !this.muted;
    save('muted', this.muted);
  }

  play (event: GameEvent): void {
    const volume = this.hostVolume ?? (this.muted ? 0 : 1);
    if (volume === 0 || this.context === undefined) {
      return;
    }
    const { pitch, seconds } = tones[event];
    const oscillator = new OscillatorNode(this.context, { type: 'square', frequency: pitch });
    const gain = new GainNode(this.context, { gain: VOLUME * volume });
    oscillator.connect(gain).connect(this.context.destination);
    oscillator.start();
    oscillator.stop(this.context.currentTime + seconds);
  }
}
