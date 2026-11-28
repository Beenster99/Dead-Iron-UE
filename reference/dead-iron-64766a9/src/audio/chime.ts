import { CONFIG } from '../config';
import type { AudioWorld } from './spatial';

/**
 * The pay chime (sim/rewards.ts): a bright rising pair of struck notes and a soft ring under
 * them, not placed in the world (it is the game's, not a truck's). Computed, `CONFIG.audio.chime`.
 */
export function playChime(audio: AudioWorld, big: boolean): void {
  const ctx = audio.ctx;
  const C = CONFIG.audio.chime;
  const out = audio.bus('effects');
  const t0 = ctx.currentTime + 0.01;
  const notes: number[] = big ? [...C.notes, C.notes[C.notes.length - 1] * 1.5] : [...C.notes];
  notes.forEach((hz, i) => {
    const at = t0 + i * C.step;
    for (const [mul, level] of [
      [1, 1],
      [2.01, 0.3],
      [3.98, 0.12],
    ]) {
      const o = ctx.createOscillator();
      o.type = 'sine';
      o.frequency.value = hz * mul;
      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, at);
      g.gain.exponentialRampToValueAtTime(C.gain * level, at + 0.008);
      g.gain.exponentialRampToValueAtTime(0.0001, at + C.ring);
      o.connect(g).connect(out);
      o.start(at);
      o.stop(at + C.ring + 0.05);
    }
  });
}
