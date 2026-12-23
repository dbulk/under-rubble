import type { GameEvent } from './game.ts';
import { load, save } from './storage.ts';

const VOLUME = 0.08;
const CHIME = { pitch: 660, seconds: 0.8 };

const tones: Record<GameEvent, { pitch: number, seconds: number }> = {
  dug: { pitch: 120, seconds: 0.05 },
  placed: { pitch: 210, seconds: 0.05 },
  lost: { pitch: 80, seconds: 0.15 },
  found: { pitch: 520, seconds: 0.3 },
  won: { pitch: 780, seconds: 0.5 },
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
    const { pitch, seconds } = tones[event];
    this.tone('square', pitch, seconds, VOLUME);
  }

  /** A soft chime for the sign of the relic, louder the stronger it is */
  chime (strength: number): void {
    this.tone('sine', CHIME.pitch, CHIME.seconds, VOLUME * (0.3 + 0.7 * strength), true);
  }

  private tone (type: OscillatorType, pitch: number, seconds: number, loudness: number, fades = false): void {
    const volume = this.hostVolume ?? (this.muted ? 0 : 1);
    if (volume === 0 || this.context === undefined) {
      return;
    }
    const oscillator = new OscillatorNode(this.context, { type, frequency: pitch });
    const gain = new GainNode(this.context, { gain: loudness * volume });
    const end = this.context.currentTime + seconds;
    if (fades) {
      gain.gain.setValueAtTime(loudness * volume, this.context.currentTime);
      gain.gain.exponentialRampToValueAtTime(0.0001, end);
    }
    oscillator.connect(gain).connect(this.context.destination);
    oscillator.start();
    oscillator.stop(end);
  }
}
