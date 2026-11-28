import { describe, expect, it } from 'vitest';
import SRC from '../src/audio/pipesProcessor.js?raw';
import { exhaustVoice } from '../src/audio/truckAudio';
import { CONFIG } from '../src/config';

/**
 * The diesel's pipes (src/audio/pipesProcessor.js), run under Node: the same file the browser's
 * audio thread runs, rendered to an array and measured. Sound can't be listened to here, so
 * these say what can be said with numbers: that it follows the engine it is given.
 */
const RATE = 48000;

interface Params {
  rpm: number;
  load?: number;
  boost?: number;
  fire?: number;
}

/** One engine's voice: `seconds` of it at these settings (or settings that change with time). */
function render(seconds: number, params: Params | ((t: number) => Params), opts: Record<string, number> = {}): Float32Array {
  let Proc: any = null;
  class AudioWorkletProcessor {}
  new Function('AudioWorkletProcessor', 'registerProcessor', 'sampleRate', SRC)(AudioWorkletProcessor, (_: string, c: unknown) => (Proc = c), RATE);
  const node = new Proc({ processorOptions: { cylinders: 6, maxRpm: 2700, size: 1.1, ...opts } });
  const n = Math.round((seconds * RATE) / 128) * 128;
  const out = new Float32Array(n);
  for (let i = 0; i < n; i += 128) {
    const v = typeof params === 'function' ? params(i / RATE) : params;
    node.process([], [[out.subarray(i, i + 128)]], { rpm: [v.rpm], load: [v.load ?? 0], boost: [v.boost ?? 0], fire: [v.fire ?? 0] });
  }
  return out;
}

/** Root mean square of the last `tail` s. */
function level(a: Float32Array, tail = 1): number {
  let s = 0;
  const from = Math.max(0, a.length - tail * RATE);
  for (let i = from; i < a.length; i++) s += a[i] * a[i];
  return Math.sqrt(s / (a.length - from));
}

/** The power at one frequency over the last second (Goertzel's sum). */
function at(a: Float32Array, hz: number): number {
  const from = a.length - RATE;
  let re = 0;
  let im = 0;
  for (let i = 0; i < RATE; i++) {
    const w = 0.5 - 0.5 * Math.cos((2 * Math.PI * i) / RATE);
    re += a[from + i] * w * Math.cos((2 * Math.PI * hz * i) / RATE);
    im += a[from + i] * w * Math.sin((2 * Math.PI * hz * i) / RATE);
  }
  return re * re + im * im;
}

/** The power between two frequencies, a sample every `step` Hz. */
function band(a: Float32Array, lo: number, hi: number, step = 20): number {
  let s = 0;
  for (let f = lo; f <= hi; f += step) s += at(a, f);
  return s;
}

const idle: Params = { rpm: 560, load: 0.1, fire: 1 };
const pulling: Params = { rpm: 1400, load: 0.95, fire: 1 };

describe("the diesel's pipes", () => {
  it('are silent when she is stopped, and never blow up', () => {
    expect(level(render(1, { rpm: 0 }))).toBe(0);
    for (const p of [idle, pulling, { rpm: 4000, load: 1, boost: 1, fire: 1 }]) {
      const a = render(2, p);
      let peak = 0;
      for (const v of a) {
        expect(Number.isFinite(v)).toBe(true);
        peak = Math.max(peak, Math.abs(v));
      }
      expect(peak).toBeLessThanOrEqual(0.75);
    }
  });

  it('fire at the right rate for four, six and eight cylinders', () => {
    for (const [cylinders, rpm] of [
      [6, 560],
      [6, 2000],
      [4, 900],
      [8, 1200],
    ]) {
      const f = (cylinders * rpm) / 120;
      const a = render(3, { rpm, load: 0.3, fire: 1 }, { cylinders });
      // (The firing frequency stands above what lies a third either side of it.)
      expect(at(a, f)).toBeGreaterThan(at(a, f * 0.7) * 3);
      expect(at(a, f)).toBeGreaterThan(at(a, f * 1.3) * 3);
    }
  });

  it('bark under load: at the same revs, more fuel is louder and brighter', () => {
    const light = render(2, { rpm: 1400, load: 0.15, fire: 1 });
    const heavy = render(2, pulling);
    expect(level(heavy)).toBeGreaterThan(level(light) * 1.6);
    const bright = (a: Float32Array) => band(a, 500, 4000) / band(a, 40, 4000);
    expect(bright(heavy)).toBeGreaterThan(bright(light) * 1.3);
  });

  it('only chuff when she is turned without firing, and have no starter of their own', () => {
    const cranked = render(2, { rpm: 180, fire: 0 });
    expect(level(cranked)).toBeGreaterThan(0.005);
    expect(level(cranked)).toBeLessThan(level(render(2, idle)) * 0.8);
    // (The digger's starter whined at 120 + 2.1 x rpm Hz: there is nothing standing there now.)
    const whine = 120 + 180 * 2.1;
    expect(at(cranked, whine)).toBeLessThan(band(cranked, whine - 200, whine + 200) / 5);
  });

  it('whistle only with a turbocharger', () => {
    const none = render(2, { rpm: 1800, load: 0.8, boost: 0, fire: 1 });
    const blown = render(2, { rpm: 1800, load: 0.8, boost: 0.6, fire: 1 });
    expect(band(blown, 4500, 9500, 100)).toBeGreaterThan(band(none, 4500, 9500, 100) * 4);
  });

  it('a bigger engine is tuned lower', () => {
    const centre = (a: Float32Array) => {
      let s = 0;
      let w = 0;
      for (let f = 40; f <= 5000; f += 20) {
        const p = at(a, f);
        s += p * f;
        w += p;
      }
      return s / w;
    };
    expect(centre(render(2, pulling, { size: 1.25 }))).toBeLessThan(centre(render(2, pulling, { size: 0.85 })));
  });

  it("each kind's own exhaust: the Ranger's voice as it was, the others' notes their own", () => {
    const P = CONFIG.audio.engine.pipes;
    const at1500 = { rpm: 1500, load: 0.5, fire: 1 };
    // The Ranger's drawn exhaust gives exactly the voice she had before kinds had their own.
    const before = render(1.5, at1500, { cylinders: 6, size: P.size.ranger, pipe: P.pipe });
    const now = render(1.5, at1500, { cylinders: 6, size: P.size.ranger, ...exhaustVoice('ranger') });
    expect(Array.from(now).every((v, k) => Math.abs(v - before[k]) < 1e-6)).toBe(true);
    // The same engine through each kind's pipe: a different note each. (Her spectrum's shape in
    // quarter-octave bands from 40 Hz, in dB about its own mean; two kinds differ by the RMS of
    // the difference: 1 dB is about what an ear just tells apart.)
    const shape = (k: string): number[] => {
      const a = render(2, at1500, { cylinders: 6, size: 1.1, ...exhaustVoice(k) });
      const db: number[] = [];
      for (let q = 0; q < 24; q++) {
        const lo = 40 * Math.pow(2, q / 4);
        let p = 0;
        for (let f = lo; f < lo * Math.pow(2, 0.25); f += 5) p += at(a, f);
        db.push(10 * Math.log10(p + 1e-12));
      }
      const mean = db.reduce((x, y) => x + y) / db.length;
      return db.map((v) => v - mean);
    };
    const kinds = ['ranger', 'drover', 'scout', 'wayfarer'];
    const s = kinds.map(shape);
    for (let i = 0; i < s.length; i++)
      for (let j = i + 1; j < s.length; j++) {
        const d = Math.sqrt(s[i].reduce((sum, v, q) => sum + (v - s[j][q]) ** 2, 0) / s[i].length);
        expect(d, `${kinds[i]} and ${kinds[j]}`).toBeGreaterThan(1.5);
      }
    // The Surveyor and the Carrier stand on the Ranger's stack: hers.
    expect(exhaustVoice('surveyor')).toEqual(exhaustVoice('ranger'));
  });

  it("a four's tick-over is no clickier than a six's (the Scout's \"clicking\")", () => {
    // How much the sharpest 1 ms in a hundred stands above the average, in the signal's top end.
    const clicks = (a: Float32Array): number => {
      const e: number[] = [];
      for (let i = RATE; i + 48 < a.length; i += 48) {
        let s = 0;
        for (let k = 0; k < 48; k++) s += (a[i + k] - 2 * a[i + k - 1] + a[i + k - 2]) ** 2;
        e.push(s);
      }
      const mean = e.reduce((x, y) => x + y, 0) / e.length;
      return e.sort((x, y) => x - y)[Math.floor(e.length * 0.99)] / mean;
    };
    const P = CONFIG.audio.engine.pipes;
    const idle = { rpm: 620, load: 0.1, fire: 1 };
    const scout = clicks(render(3, idle, { cylinders: 4, size: P.size.scout, ...exhaustVoice('scout') }));
    const ranger = clicks(render(3, idle, { cylinders: 6, size: P.size.ranger, ...exhaustVoice('ranger') }));
    const scoutBefore = clicks(render(3, idle, { cylinders: 4, size: P.size.scout, pipe: P.pipe }));
    expect(scout).toBeLessThan(ranger * 1.15);
    expect(scout).toBeLessThan(scoutBefore * 0.7);
  });
});
