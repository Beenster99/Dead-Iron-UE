import { describe, expect, it } from 'vitest';
import { CONFIG } from '../src/config';
import JET from '../src/audio/jetSuitProcessor.js?raw';

/**
 * The jet suit's turbines (change set 292; src/audio/jetSuitProcessor.js), run under Node: the
 * same file the browser's audio thread runs. Sound can't be listened to here, so these measure:
 * silent at rest, the howl at each turbine's shaft speed, the blades' whine at idle, the roar
 * growing far louder flat out, the light-off's low whump, nothing clipping, and silence after.
 */
const RATE = 48000;
const S = CONFIG.jetSuit.sound;
const IDLE = CONFIG.jetSuit.idle;

/* eslint-disable @typescript-eslint/no-explicit-any */
function load(): any {
  let Proc: any = null;
  class AudioWorkletProcessor {
    port: { onmessage: ((ev: { data: unknown }) => void) | null } = { onmessage: null };
  }
  new Function('AudioWorkletProcessor', 'registerProcessor', 'sampleRate', JET)(AudioWorkletProcessor, (_: string, c: unknown) => (Proc = c), RATE);
  return new Proc({ processorOptions: { seed: 7, gain: S.gain, full: S.full, idle: IDLE, blades: S.blades, top: S.top, roarHz: S.roarHz, lightOff: S.lightOff, detune: S.detune, knee: S.knee, ratio: S.ratio } });
}

/** `seconds` of sound, its spools set each 1/60 s by `spoolAt(t)`. */
function render(seconds: number, spoolAt: (t: number) => number): Float32Array {
  const node = load();
  const n = Math.round((seconds * RATE) / 128) * 128;
  const out = new Float32Array(n);
  let next = 0;
  for (let i = 0; i < n; i += 128) {
    const t = i / RATE;
    if (t >= next) {
      const s = spoolAt(t);
      node.port.onmessage({ data: { spool: [s, s, s], lit: s > 0 ? 1 : 0 } });
      next += 1 / 60;
    }
    node.process([], [[out.subarray(i, i + 128)]]);
  }
  return out;
}

function rms(a: Float32Array, from: number, to: number): number {
  let s = 0;
  const i0 = Math.round(from * RATE);
  const i1 = Math.min(a.length, Math.round(to * RATE));
  for (let i = i0; i < i1; i++) s += a[i] * a[i];
  return Math.sqrt(s / Math.max(1, i1 - i0));
}

/** How strong a frequency is over a stretch (one bin of the spectrum). */
function power(a: Float32Array, from: number, to: number, f: number): number {
  const i0 = Math.round(from * RATE);
  const n = Math.round((to - from) * RATE);
  let re = 0;
  let im = 0;
  for (let i = 0; i < n; i++) {
    const ph = (2 * Math.PI * f * i) / RATE;
    re += a[i0 + i] * Math.cos(ph);
    im += a[i0 + i] * Math.sin(ph);
  }
  return Math.sqrt(re * re + im * im) / n;
}
/** The strongest frequency between `lo` and `hi` Hz, in `step` Hz steps. */
function peak(a: Float32Array, from: number, to: number, lo: number, hi: number, step = 2): number {
  let best = 0;
  let bestF = 0;
  for (let f = lo; f <= hi; f += step) {
    const p = power(a, from, to, f);
    if (p > best) [best, bestF] = [p, f];
  }
  return bestF;
}
const maxAbs = (a: Float32Array) => a.reduce((m, x) => Math.max(m, Math.abs(x)), 0);

describe('jet suit sound', () => {
  it('is silent at rest', () => {
    expect(rms(render(0.5, () => 0), 0, 0.5)).toBeLessThan(1e-6);
  });

  it('howls at its shafts\' speed at idle, with the blades\' whine above', () => {
    const a = render(1.2, () => IDLE);
    const shaft = S.full * IDLE;
    expect(Math.abs(peak(a, 0.6, 1.1, shaft * 0.8, shaft * 1.2) - shaft)).toBeLessThan(shaft * 0.02);
    // (The blades' pass at seven times the shaft: well above the floor around it.)
    const blade = S.blades * shaft;
    expect(power(a, 0.6, 1.1, blade)).toBeGreaterThan(5 * power(a, 0.6, 1.1, blade * 1.11));
  });

  it('flat out it is louder (held down by its compressor), its howl near the top speed and its whine gone above hearing', () => {
    const idle = render(1.2, () => IDLE);
    const full = render(1.2, () => 1);
    // (Louder, but held down by its compressor: owner, 28 Nov 2026, it "overwhelms the Quest speakers" flat out.
    // Before the compressor it was 2.7 times idle, 0.13 rms; now about 1.75 times, under 0.1.)
    expect(rms(full, 0.6, 1.1)).toBeGreaterThan(1.6 * rms(idle, 0.6, 1.1));
    expect(rms(full, 0.6, 1.1)).toBeLessThan(0.1);
    expect(Math.abs(peak(full, 0.6, 1.1, 1700, 2000) - S.full)).toBeLessThan(S.full * 0.02);
    expect(maxAbs(full)).toBeLessThan(0.98);
  });

  it('lights off with a low whump as it spools up from rest, and is silent again after it runs down', () => {
    // Up from rest to idle over three seconds (lighting up), held, then run down.
    const a = render(6, (t) => (t < 3 ? (IDLE * t) / 3 : t < 4.5 ? IDLE : 0));
    const off = (S.lightOff * 3);
    // (The whump: low notes just after the light-off, far stronger than just before it.)
    const low = (from: number) => power(a, from, from + 0.1, 60) + power(a, from, from + 0.1, 75) + power(a, from, from + 0.1, 85);
    expect(low(off + 0.02)).toBeGreaterThan(4 * low(off - 0.25));
    expect(rms(a, 5.3, 6)).toBeLessThan(1e-3);
  });
});
