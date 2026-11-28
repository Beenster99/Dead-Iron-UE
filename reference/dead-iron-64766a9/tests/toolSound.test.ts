import { describe, expect, it } from 'vitest';
import TOOL from '../src/audio/toolProcessor.js?raw';
import TABLE from '../public/audio/tools/tools.json?raw';
import { CONFIG } from '../src/config';

/**
 * The restoration tools' sounds (change set 271; src/audio/toolProcessor.js), run under Node: the
 * same file the browser's audio thread runs. Sound can't be listened to here, so these measure:
 * each tool is heard while it works and not after, nothing clips, the grinder's note is its
 * motor's, it coasts down when let go, and a hammer blow rings and dies.
 */
const RATE = 48000;

/* eslint-disable @typescript-eslint/no-explicit-any */
function load(): any {
  let Proc: any = null;
  class AudioWorkletProcessor {
    port: { onmessage: ((ev: { data: unknown }) => void) | null } = { onmessage: null };
  }
  new Function('AudioWorkletProcessor', 'registerProcessor', 'sampleRate', TOOL)(AudioWorkletProcessor, (_: string, c: unknown) => (Proc = c), RATE);
  return new Proc({ processorOptions: { seed: 99, gain: 0.6 } });
}

/** `seconds` of sound, with messages sent at their times. */
function render(seconds: number, msgs: { at: number; data: Record<string, unknown> }[]): Float32Array {
  const node = load();
  const n = Math.round((seconds * RATE) / 128) * 128;
  const out = new Float32Array(n);
  for (let i = 0; i < n; i += 128) {
    for (const m of msgs) if (m.at * RATE >= i && m.at * RATE < i + 128) node.port.onmessage({ data: m.data });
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

/** The strongest frequency between `lo` and `hi` Hz over a stretch (a plain search of the spectrum). */
function peak(a: Float32Array, from: number, to: number, lo: number, hi: number): number {
  const i0 = Math.round(from * RATE);
  const n = Math.round((to - from) * RATE);
  let best = 0;
  let bestF = 0;
  for (let f = lo; f <= hi; f += 1) {
    let re = 0;
    let im = 0;
    for (let i = 0; i < n; i += 2) {
      const ph = (2 * Math.PI * f * i) / RATE;
      re += a[i0 + i] * Math.cos(ph);
      im += a[i0 + i] * Math.sin(ph);
    }
    const p = re * re + im * im;
    if (p > best) [best, bestF] = [p, f];
  }
  return bestF;
}

describe('the restoration tools are heard', () => {
  for (const tool of ['grinder', 'brush', 'spray', 'welder', 'filler']) {
    it(`the ${tool}: heard while it works, silent once it has stopped, never clipping`, () => {
      const a = render(4, [
        { at: 0, data: { tool, on: 1, load: 1, rough: 0.4, sheet: 1 } },
        { at: 1.5, data: { on: 0, load: 0 } },
      ]);
      const working = rms(a, 0.5, 1.5);
      expect(working).toBeGreaterThan(0.005);
      let most = 0;
      for (const v of a) most = Math.max(most, Math.abs(v));
      expect(most).toBeLessThan(1);
      // (The grinder coasts down over a few seconds; the rest stop at once.)
      expect(rms(a, 3.6, 4)).toBeLessThan(working * (tool === 'grinder' ? 0.5 : 0.05));
    });
  }

  it("the grinder's note is its motor's (about 180 Hz), and lower when the disc is pressed in", () => {
    const free = render(2, [{ at: 0, data: { tool: 'grinder', on: 1, load: 0 } }]);
    const f = peak(free, 1.5, 1.9, 120, 260);
    expect(f).toBeGreaterThan(170);
    expect(f).toBeLessThan(195);
    const pressed = render(4, [{ at: 0, data: { tool: 'grinder', on: 1, load: 1 } }]);
    const g = peak(pressed, 2.9, 3.9, 140, 200);
    expect(g, `${f} free, ${g} pressed`).toBeLessThan(f - 10);
  });

  it('a hammer blow rings and dies away', () => {
    const a = render(1.5, [{ at: 0.1, data: { tool: 'hammer', on: 0, strike: 1, dent: 0 } }]);
    expect(rms(a, 0.1, 0.2)).toBeGreaterThan(0.01);
    expect(rms(a, 1.2, 1.5)).toBeLessThan(rms(a, 0.1, 0.2) * 0.05);
  });
});

/**
 * The recorded tools (change set 301; audio/toolSamples.ts): every set the game is set to play is in
 * public/audio/tools (its MP3 and its place in tools.json), a loop set has its one piece and a set of
 * blows several, and each piece has a place.
 */
describe("the tools' recordings", () => {
  const S = CONFIG.audio.layers.tools.samples;
  const table = JSON.parse(TABLE) as Record<string, { shape: string; pieces: [number, number, number][] }>;
  // (The MP3s there, by name.)
  const files = Object.keys(import.meta.glob('../public/audio/tools/*.mp3', { query: '?url', eager: true })).map((f) => f.split('/').pop());
  for (const [use, id] of Object.entries(S.sets)) {
    if (!id) continue;
    it(`${use}: ${id} is there`, () => {
      expect(table[id], `${id} in tools.json`).toBeTruthy();
      expect(files).toContain(`${id}.mp3`);
      const loops = ['grinder', 'spin', 'welder', 'brush', 'spray'].includes(use);
      expect(table[id].shape === 'loop').toBe(loops);
      if (loops) expect(table[id].pieces.length).toBe(1);
      else expect(table[id].pieces.length).toBeGreaterThan(0);
      for (const [at, len] of table[id].pieces) expect(at > 0 && len > 0).toBe(true);
    });
  }
});
