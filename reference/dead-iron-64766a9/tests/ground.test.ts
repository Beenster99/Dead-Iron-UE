import { describe, expect, it } from 'vitest';
import GROUND from '../src/audio/groundProcessor.js?raw';
import NATURE from '../src/audio/natureProcessor.js?raw';
import { CONFIG } from '../src/config';

/**
 * The ground under her and the world's wind and water (src/audio/groundProcessor.js,
 * natureProcessor.js), run under Node: the same files the browser's audio thread runs, rendered
 * to arrays and measured. Sound can't be listened to here, so these say what can be said with
 * numbers: that gravel is grains and not a hiss, that the tread's hum follows her speed, that a
 * blow rings and dies, that the wind gusts and water is bubbles.
 */
const RATE = 48000;

/* eslint-disable @typescript-eslint/no-explicit-any */
function load(src: string, opts: Record<string, unknown> = {}): any {
  let Proc: any = null;
  class AudioWorkletProcessor {
    port: { onmessage: ((ev: { data: unknown }) => void) | null } = { onmessage: null };
  }
  new Function('AudioWorkletProcessor', 'registerProcessor', 'sampleRate', src)(AudioWorkletProcessor, (_: string, c: unknown) => (Proc = c), RATE);
  return new Proc({ processorOptions: { seed: 4242, ...opts } });
}

const GROUND_PARAMS = ['speed', 'gravel', 'grass', 'earth', 'tarmac', 'slide', 'squelch', 'rough', 'scrape', 'wind', 'leafF', 'leafR', 'twist', 'wear', 'loadF', 'loadR'];
const NATURE_PARAMS = ['wind', 'cover', 'needles', 'burn', 'swift', 'spate', 'far', 'shore', 'sea'];

/** `seconds` of the ground's sound at these settings, with blows struck at their times: what goes through the air, and what through her structure. */
function ground(seconds: number, p: Record<string, number>, blows: { at: number; kind: string; mag: number }[] = [], opts: Record<string, unknown> = {}): { air: Float32Array; str: Float32Array } {
  const node = load(GROUND, opts);
  const n = Math.round((seconds * RATE) / 128) * 128;
  const air = new Float32Array(n);
  const str = new Float32Array(n);
  const q: Record<string, number[]> = {};
  for (const k of GROUND_PARAMS) q[k] = [p[k] ?? (k === 'wear' ? 0.5 : k === 'loadF' || k === 'loadR' ? 1 : 0)];
  for (let i = 0; i < n; i += 128) {
    for (const b of blows) if (b.at * RATE >= i && b.at * RATE < i + 128) node.port.onmessage({ data: { blow: b.kind, mag: b.mag } });
    node.process([], [[air.subarray(i, i + 128)], [str.subarray(i, i + 128)]], q);
  }
  return { air, str };
}

/** The world's: [left, right, burn, shore]. */
function nature(seconds: number, p: Record<string, number>): Float32Array[] {
  const node = load(NATURE);
  const n = Math.round((seconds * RATE) / 128) * 128;
  const o = [0, 1, 2, 3].map(() => new Float32Array(n));
  const q: Record<string, number[]> = {};
  for (const k of NATURE_PARAMS) q[k] = [p[k] ?? 0];
  for (let i = 0; i < n; i += 128) node.process([], [[o[0].subarray(i, i + 128), o[1].subarray(i, i + 128)], [o[2].subarray(i, i + 128)], [o[3].subarray(i, i + 128)]], q);
  return o;
}

function rms(a: Float32Array, from = 0, to = a.length / RATE): number {
  let s = 0;
  const i0 = Math.round(from * RATE);
  const i1 = Math.min(a.length, Math.round(to * RATE));
  for (let i = i0; i < i1; i++) s += a[i] * a[i];
  return Math.sqrt(s / Math.max(1, i1 - i0));
}

/** How spiky a sound is: 3 for a steady hiss (any filtered noise), far more for separate events. */
function spikiness(a: Float32Array, from = 0.5): number {
  let m2 = 0;
  let m4 = 0;
  const i0 = Math.round(from * RATE);
  for (let i = i0; i < a.length; i++) {
    m2 += a[i] * a[i];
    m4 += a[i] ** 4;
  }
  const n = a.length - i0;
  return m4 / n / ((m2 / n) ** 2 || 1);
}

/** Roughly how high a sound is: its zero crossings a second, halved (Hz). */
function pitch(a: Float32Array, from = 0.5): number {
  let z = 0;
  const i0 = Math.round(from * RATE);
  for (let i = i0 + 1; i < a.length; i++) if (a[i] >= 0 !== a[i - 1] >= 0) z++;
  return z / 2 / ((a.length - i0) / RATE);
}

/** The power at one frequency over the last two seconds (Goertzel's sum). */
function at(a: Float32Array, hz: number): number {
  const n = RATE * 2;
  const from = a.length - n;
  let re = 0;
  let im = 0;
  for (let i = 0; i < n; i++) {
    const w = 0.5 - 0.5 * Math.cos((2 * Math.PI * i) / n);
    re += a[from + i] * w * Math.cos((2 * Math.PI * hz * i) / RATE);
    im += a[from + i] * w * Math.sin((2 * Math.PI * hz * i) / RATE);
  }
  return (re * re + im * im) / n;
}

const finite = (a: Float32Array): boolean => a.every((v) => Number.isFinite(v));

/** Above `fc` Hz only (a one-pole highpass): the crunch without the rumble and the tyre's hum under it. */
function above(x: Float32Array, fc: number): Float32Array {
  const k = Math.exp((-2 * Math.PI * fc) / RATE);
  const y = new Float32Array(x.length);
  let px = 0;
  let py = 0;
  for (let i = 0; i < x.length; i++) {
    py = k * (py + x[i] - px);
    px = x[i];
    y[i] = py;
  }
  return y;
}

/**
 * How much a sound RINGS: the strongest likeness of it to itself half a millisecond to three
 * milliseconds later. A click with no pitch forgets itself at once (near 0); a little resonance
 * plinking at a note (a drop of water, the change set 246 gravel) keeps on (0.2 to 0.4).
 */
function ringing(x: Float32Array, from = 1): number {
  const i0 = Math.round(from * RATE);
  let r0 = 0;
  for (let i = i0; i < x.length; i++) r0 += x[i] * x[i];
  let most = 0;
  for (let lag = 24; lag <= 144; lag += 3) {
    let r = 0;
    for (let i = i0; i < x.length - lag; i++) r += x[i] * x[i + lag];
    most = Math.max(most, Math.abs(r / (r0 || 1)));
  }
  return most;
}

describe('the ground under her', () => {
  it('is silent when she stands still', () => {
    const { air, str } = ground(1, { gravel: 1 });
    expect(rms(air)).toBe(0);
    expect(rms(str)).toBe(0);
  });

  it('makes gravel of separate stones, never a hiss: at a crawl each crunch stands out, and at speed it is still grainy', () => {
    const crawl = ground(4, { speed: 1.5, gravel: 1 }).air;
    const quick = ground(4, { speed: 12, gravel: 1 }).air;
    expect(spikiness(crawl)).toBeGreaterThan(15);
    expect(spikiness(quick)).toBeGreaterThan(5);
    expect(rms(quick, 0.5)).toBeGreaterThan(rms(crawl, 0.5) * 2);
    expect(finite(quick)).toBe(true);
  });

  it('makes gravel DRY: its stones click with no pitch (no plinks of water), and come in crunches, not an even patter', () => {
    for (const speed of [1.5, 5, 12]) {
      const hi = above(ground(4, { speed, gravel: 1 }).air, 1000);
      expect(ringing(hi)).toBeLessThan(0.1);
    }
    // Bursts: a crunch's clicks come close together, so the loudness over 5 ms swings far more than an even rain's would.
    const hi = above(ground(6, { speed: 5, gravel: 1 }).air, 1000);
    const w = Math.round(0.005 * RATE);
    const e: number[] = [];
    for (let i = RATE; i + w <= hi.length; i += w) {
      let s = 0;
      for (let j = 0; j < w; j++) s += hi[i + j] ** 2;
      e.push(s);
    }
    const mean = e.reduce((a, b) => a + b, 0) / e.length;
    const sd = Math.sqrt(e.reduce((a, b) => a + (b - mean) ** 2, 0) / e.length);
    expect(sd / mean).toBeGreaterThan(2);
  });

  it('gives each ground its own voice: gravel bright and loud, earth dull, grass faint, a hard road a low hum', () => {
    const gravel = ground(3, { speed: 6, gravel: 1 }).air;
    const earth = ground(3, { speed: 6, earth: 1 }).air;
    const grass = ground(3, { speed: 6, grass: 1 }).air;
    const road = ground(3, { speed: 6, tarmac: 1 }).air;
    expect(pitch(earth)).toBeLessThan(pitch(gravel) * 0.6);
    expect(rms(grass, 0.5)).toBeLessThan(rms(gravel, 0.5) * 0.6);
    expect(rms(road, 0.5)).toBeLessThan(rms(gravel, 0.5));
    expect(pitch(road)).toBeLessThan(pitch(gravel));
  });

  it("hums on a hard road at the rate her tyres' lugs meet it: speed over their spacing", () => {
    // 9 m/s over lugs 9 cm apart: 100 a second; at 13.5 m/s, 150.
    const slow = ground(4, { speed: 9, tarmac: 1 }).str;
    const fast = ground(4, { speed: 13.5, tarmac: 1 }).str;
    expect(at(slow, 100)).toBeGreaterThan(at(slow, 150) * 3);
    expect(at(fast, 150)).toBeGreaterThan(at(fast, 100) * 3);
  });

  it('is louder sliding than rolling: stones ploughed on gravel, a hoarse howl on a hard road', () => {
    const roll = ground(3, { speed: 8, gravel: 1 }).air;
    const drift = ground(3, { speed: 8, gravel: 1, slide: 0.8 }).air;
    expect(rms(drift, 0.5)).toBeGreaterThan(rms(roll, 0.5) * 1.6);
    expect(spikiness(drift)).toBeGreaterThan(4);
    const road = ground(3, { speed: 8, tarmac: 1 }).air;
    const howl = ground(3, { speed: 8, tarmac: 1, slide: 0.8 }).air;
    expect(rms(howl, 0.5)).toBeGreaterThan(rms(road, 0.5) * 2);
    // (The howl is a band round a wandering pitch between 600 and 1500 Hz, not a steady note.)
    expect(pitch(howl)).toBeGreaterThan(500);
    expect(pitch(howl)).toBeLessThan(2200);
  });

  it('brings the road up through her structure as a low rumble, the stones through the air', () => {
    const { air, str } = ground(3, { speed: 8, gravel: 1 });
    expect(pitch(str)).toBeLessThan(200);
    expect(pitch(air)).toBeGreaterThan(800);
  });

  it('squelches in soft ground dully: low, no ringing note, quieter than gravel; a spinning wheel churns it', () => {
    const bog = ground(4, { speed: 3, earth: 1, squelch: 1 }).air;
    const gravel = ground(4, { speed: 3, gravel: 1 }).air;
    expect(pitch(bog)).toBeLessThan(800);
    expect(rms(above(bog, 1500), 0.5)).toBeLessThan(rms(above(gravel, 1500), 0.5) * 0.5);
    expect(rms(bog, 0.5)).toBeLessThan(rms(gravel, 0.5));
    const spin = ground(4, { speed: 0.3, earth: 1, squelch: 1, slide: 1 }).air;
    expect(rms(spin, 0.5)).toBeGreaterThan(rms(bog, 0.5) * 1.3);
    // (Soft ground gives rather than crunches: less of the dry crunch than spinning on firm earth.)
    const firmSpin = ground(4, { speed: 0.3, earth: 1, slide: 1 }).air;
    expect(rms(above(spin, 1000), 0.5)).toBeLessThan(rms(above(firmSpin, 1000), 0.5));
    expect(finite(spin)).toBe(true);
    expect(rms(ground(3, { speed: 5, rough: 0.8 }).air, 0.5)).toBeGreaterThan(0.002);
    expect(rms(ground(3, { speed: 5, rough: 0 }).air, 0.5)).toBe(0);
  });
});

describe('a blow on her', () => {
  const struck = (kind: string, mag = 1) => ground(2, {}, [{ at: 0.5, kind, mag }]);

  it('rings and dies away, and leaves silence', () => {
    for (const kind of ['bump', 'landing', 'knock', 'topout', 'lash', 'groan']) {
      const { air, str } = struck(kind);
      expect(rms(air, 0, 0.45)).toBe(0);
      expect(rms(air, 0.5, 0.8)).toBeGreaterThan(0.0015);
      expect(rms(air, 1.8, 2)).toBeLessThan(rms(air, 0.5, 0.8) * 0.02);
      expect(finite(air) && finite(str)).toBe(true);
    }
  });

  it('is deep on rubber and sharp on steel: the bump rubber reaches only her low notes, the rebound rings the springs', () => {
    expect(pitch(struck('bump').air, 0.5)).toBeLessThan(120);
    expect(pitch(struck('topout').air, 0.5)).toBeGreaterThan(pitch(struck('bump').air, 0.5) * 1.3);
  });

  it('is harder the harder she is hit, and comes more through her structure than through the air', () => {
    const soft = struck('landing', 0.3);
    const hard = struck('landing', 1.2);
    expect(rms(hard.str, 0.5, 0.9)).toBeGreaterThan(rms(soft.str, 0.5, 0.9) * 2.5);
    expect(rms(hard.str, 0.5, 0.9)).toBeGreaterThan(rms(hard.air, 0.5, 0.9) * 1.5);
  });

  it('is never the same twice', () => {
    const { str } = ground(3, {}, [
      { at: 0.5, kind: 'bump', mag: 1 },
      { at: 1.7, kind: 'bump', mag: 1 },
    ]);
    let same = 0;
    let a2 = 0;
    let b2 = 0;
    const n = Math.round(0.4 * RATE);
    for (let i = 0; i < n; i++) {
      const a = str[Math.round(0.5 * RATE) + i];
      const b = str[Math.round(1.7 * RATE) + i];
      same += a * b;
      a2 += a * a;
      b2 += b * b;
    }
    expect(Math.abs(same / Math.sqrt(a2 * b2))).toBeLessThan(0.97);
  });
});

describe("the world's wind and water", () => {
  it('gusts: the wind is never steady, and blows louder and brighter the harder it blows', () => {
    const [l, r] = nature(30, { wind: 0.4 });
    let lo = Infinity;
    let hi = 0;
    for (let t = 1; t < 29; t += 0.5) {
      const v = rms(l, t, t + 0.5);
      lo = Math.min(lo, v);
      hi = Math.max(hi, v);
    }
    expect(hi / lo).toBeGreaterThan(1.6);
    const gale = nature(20, { wind: 1.4 })[0];
    expect(rms(gale, 1)).toBeGreaterThan(rms(l, 1) * 3);
    expect(pitch(gale, 1)).toBeGreaterThan(pitch(l, 1) * 1.5);
    // Round you: the two ears share the gusts but not every buffet.
    let same = 0;
    let a2 = 0;
    let b2 = 0;
    for (let i = RATE; i < l.length; i++) {
      same += l[i] * r[i];
      a2 += l[i] * l[i];
      b2 += r[i] * r[i];
    }
    const alike = same / Math.sqrt(a2 * b2);
    expect(alike).toBeGreaterThan(0.3);
    expect(alike).toBeLessThan(0.9);
    expect(finite(gale)).toBe(true);
  });

  it('puts the trees in the wind: more to hear under them, brighter in leaves than in needles', () => {
    const open = nature(15, { wind: 0.9 })[0];
    const leaves = nature(15, { wind: 0.9, cover: 1, needles: 0 })[0];
    const needles = nature(15, { wind: 0.9, cover: 1, needles: 1 })[0];
    expect(pitch(leaves, 1)).toBeGreaterThan(pitch(open, 1) * 2);
    expect(pitch(leaves, 1)).toBeGreaterThan(pitch(needles, 1));
    expect(rms(needles, 1)).toBeGreaterThan(rms(open, 1));
  });

  it('makes a burn of bubbles: busier when swift, deeper in spate, only a wash from far off, and nothing where there is none', () => {
    expect(rms(nature(2, { wind: 0.3 })[2])).toBe(0);
    const slow = nature(10, { burn: 1, swift: 0.2 })[2];
    const swift = nature(10, { burn: 1, swift: 1 })[2];
    const spate = nature(10, { burn: 1, swift: 1, spate: 1 })[2];
    const far = nature(10, { burn: 1, swift: 0.6, far: 1 })[2];
    expect(spikiness(slow, 1)).toBeGreaterThan(4.5);
    expect(rms(swift, 1)).toBeGreaterThan(rms(slow, 1) * 1.3);
    expect(pitch(spate, 1)).toBeLessThan(pitch(swift, 1) * 0.7);
    expect(spikiness(far, 1)).toBeLessThan(spikiness(slow, 1));
    expect(finite(spate) && finite(slow)).toBe(true);
  });

  it('breaks waves on the sea shore, each coming and going, and only laps on a tarn', () => {
    const sea = nature(40, { shore: 1, sea: 1 })[3];
    let lo = Infinity;
    let hi = 0;
    for (let t = 1; t < 39; t += 0.5) {
      const v = rms(sea, t, t + 0.5);
      lo = Math.min(lo, v);
      hi = Math.max(hi, v);
    }
    expect(hi / Math.max(lo, 1e-9)).toBeGreaterThan(8);
    const tarn = nature(40, { shore: 1, sea: 0 })[3];
    expect(rms(tarn, 1)).toBeLessThan(rms(sea, 1));
    expect(rms(tarn, 1)).toBeGreaterThan(0.002);
    expect(finite(sea) && finite(tarn)).toBe(true);
  });
});

/**
 * Stand-in recordings for the tests (the real ones are MP3s the browser decodes): each set a run of pieces, each a
 * steady note under a quick rise and a slow fall, the set's own note, so what plays can be told apart by pitch.
 */
function pieces(hz: number, count = 8, len = 0.2): { data: Float32Array; at: Int32Array; n: Int32Array; e: Float32Array } {
  const n = Math.round(len * RATE);
  const gap = Math.round(0.05 * RATE);
  const data = new Float32Array(count * (n + gap) + 2);
  const at = new Int32Array(count);
  const ns = new Int32Array(count);
  const e = new Float32Array(count);
  for (let k = 0; k < count; k++) {
    at[k] = k * (n + gap);
    ns[k] = n;
    e[k] = k / (count - 1);
    for (let i = 0; i < n; i++) data[at[k] + i] = 0.7 * Math.sin((2 * Math.PI * hz * i) / RATE) * Math.min(1, i / 100) * Math.exp((-3 * i) / n);
  }
  return { data, at, n: ns, e };
}
// (The hits' notes are far above anything of the computed thud's, so each layer can be told apart.)
const SETS = { leaf: pieces(2000), frame: pieces(600, 6, 0.4), bang: pieces(5200, 6, 0.3), rattle: pieces(7000, 6, 0.4), load: pieces(9500, 6, 0.4) };
/** Pitch of what sounds (zero crossings a second, over the samples that are not silent). */
function tone(a: Float32Array, from = 0.5): number {
  let z = 0;
  let live = 0;
  for (let i = Math.round(from * RATE) + 1; i < a.length; i++) {
    if (Math.abs(a[i]) < 1e-5) continue;
    live++;
    if (a[i] >= 0 !== a[i - 1] >= 0) z++;
  }
  return live ? z / 2 / (live / RATE) : 0;
}

describe('her joints creak (change sets 265 and 276: friction worked out, and played on real recordings)', () => {
  type P = Record<string, number | ((t: number) => number)>;
  /** `seconds` of her joints worked as `p` says (a number, or by the time), for a truck `size` the Ranger's: the sound, and how often each joint let go. `sets`: the recordings given her (none: not yet loaded). */
  function work(seconds: number, p: P, size = 1, seed = 4242, sets: Record<string, unknown> | null = SETS, blows: { at: number; kind: string; mag: number }[] = []): { air: Float32Array; str: Float32Array; slips: number[] } {
    const node = load(GROUND, { creakSize: size, seed });
    node.port.onmessage({ data: { samples: sets } });
    const n = Math.round((seconds * RATE) / 128) * 128;
    const air = new Float32Array(n);
    const str = new Float32Array(n);
    const q: Record<string, number[]> = {};
    const rest: Record<string, number> = { wear: 0.8, loadF: 1, loadR: 1 };
    for (let i = 0; i < n; i += 128) {
      for (const k of [...GROUND_PARAMS, 'cargo']) {
        const v = p[k];
        q[k] = [typeof v === 'function' ? v(i / RATE) : (v ?? rest[k] ?? 0)];
      }
      for (const b of blows) if (b.at * RATE >= i && b.at * RATE < i + 128) node.port.onmessage({ data: { blow: b.kind, mag: b.mag } });
      node.process([], [[air.subarray(i, i + 128)], [str.subarray(i, i + 128)]], q);
    }
    return { air, str, slips: node.joints.map((j: { slips: number }) => j.slips / seconds) };
  }
  /** The same for several trucks (each joint's faces are its own): the mean of `f`. */
  const mean = (p: P, f: (o: ReturnType<typeof work>) => number, size = 1, seconds = 4): number => {
    let s = 0;
    for (let k = 0; k < 6; k++) s += f(work(seconds, p, size, 1000 + 77 * k));
    return s / 6;
  };
  /** A corner worked up and down `mm` each way, `hz` times a second (its speed, m/s). */
  const stroke = (mm: number, hz: number) => (t: number) => mm * 0.001 * 2 * Math.PI * hz * Math.cos(2 * Math.PI * hz * t);
  const loud = (o: ReturnType<typeof work>) => rms(o.air, 0.5);

  it('creaks on a long slow stroke; not standing, and not on small quick movements (they are taken up in the joint)', () => {
    const slow = mean({ leafF: stroke(50, 0.5) }, loud);
    expect(slow).toBeGreaterThan(0.002);
    expect(rms(work(2, {}).air, 0)).toBe(0);
    expect(mean({ leafF: stroke(3, 8) }, loud)).toBeLessThan(slow * 0.05);
    const o = work(4, { leafF: stroke(50, 0.5), twist: stroke(60, 0.4) });
    expect(finite(o.air) && finite(o.str)).toBe(true);
  });

  it('plays the recordings, and nothing until they have come (no computed voice)', () => {
    const p = { leafF: stroke(50, 0.5) };
    expect(rms(work(4, p, 1, 1000, null).air, 0)).toBe(0);
    // What sounds is the leaves' recording (its note, 2 kHz), not anything rung of its own.
    expect(tone(work(4, p, 1, 1000).air)).toBeGreaterThan(1800);
    expect(tone(work(4, p, 1, 1000).air)).toBeLessThan(2200);
    // A set chosen as none (no shackle recording here): the leaves alone still play.
    expect(rms(work(4, p, 1, 1000, { frame: SETS.frame }).air, 0)).toBe(0);
  });

  it('lets go the oftener the faster it is dragged (the creak rises), and slides without catching when moved fast', () => {
    const leaves = (o: ReturnType<typeof work>) => o.slips[0];
    const crawl = mean({ leafF: 0.03 }, leaves);
    const quicker = mean({ leafF: 0.12 }, leaves);
    expect(crawl).toBeGreaterThan(3);
    expect(quicker).toBeGreaterThan(crawl * 1.8);
    expect(mean({ leafF: 1.5 }, leaves)).toBeLessThan(crawl * 0.2);
    // Moved fast, it slides without catching: no squeak.
    expect(mean({ leafF: 1.5 }, loud)).toBeLessThan(mean({ leafF: 0.1 }, loud) * 0.2);
  });

  it('lets go harder the more load is on the spring: a pressed corner is louder than one hanging', () => {
    expect(mean({ leafF: 0.08, loadF: 2 }, loud)).toBeGreaterThan(mean({ leafF: 0.08, loadF: 0.5 }, loud) * 1.3);
    expect(mean({ leafF: 0.08, loadF: 2 }, loud)).toBeGreaterThan(mean({ leafF: 0.08, loadF: 0.1 }, loud) * 2);
  });

  it('is quick and high on a small truck, slow and low on a heavy one, for her springs and for her frame', () => {
    expect(mean({ leafF: 0.08 }, (o) => o.slips[0], 0.6)).toBeGreaterThan(mean({ leafF: 0.08 }, (o) => o.slips[0], 1.9) * 2);
    expect(mean({ twist: 0.08 }, (o) => o.slips[4], 0.6)).toBeGreaterThan(mean({ twist: 0.08 }, (o) => o.slips[4], 1.9) * 2);
    // The recordings played faster for the light truck, slower for the heavy (1 / her size: 1.67 and 0.53 here).
    expect(mean({ leafF: 0.08 }, (o) => tone(o.air), 0.6)).toBeGreaterThan(mean({ leafF: 0.08 }, (o) => tone(o.air), 1.9) * 2.5);
    expect(mean({ twist: 0.08 }, (o) => tone(o.str), 0.6)).toBeGreaterThan(mean({ twist: 0.08 }, (o) => tone(o.str), 1.9) * 2.5);
  });

  it('comes from her frame mostly through her structure; worn joints creak far more than greased ones', () => {
    const p = { twist: stroke(60, 0.4) };
    expect(mean(p, (o) => rms(o.str, 0.5))).toBeGreaterThan(mean(p, loud) * 1.5);
    const both = (wear: number) => mean({ leafF: stroke(50, 0.5), twist: stroke(60, 0.4), wear }, loud);
    expect(both(1)).toBeGreaterThan(both(0) * 3);
  });

  it('is quiet on a new truck and as loud as ever on a rusty one (change set 296: the owner, "if it\'s a new vehicle, creaking should be less")', () => {
    const p = { leafF: stroke(50, 0.5), twist: stroke(60, 0.4) };
    const at = (wear: number) => mean({ ...p, wear }, loud);
    const F = CONFIG.audio.chassis.creak.fresh;
    // A new one: a whisper of a rusty one's.
    expect(at(0)).toBeLessThan(at(1) * 0.15);
    // Past `full` wear: all of it (a start truck's age).
    expect(at(F.full)).toBeGreaterThan(at(1) * 0.6);
  });
});

describe('a hard hit on her stops (change set 276: the recorded bang, rattle and load over the computed thud)', () => {
  /** One blow at 0.1 s, 1.5 s rendered: the air. */
  function hitBy(kind: string, mag: number, cargo = 0, sets: Record<string, unknown> | null = SETS): Float32Array {
    const node = load(GROUND, { seed: 77 });
    node.port.onmessage({ data: { samples: sets } });
    const n = Math.round((1.5 * RATE) / 128) * 128;
    const air = new Float32Array(n);
    const str = new Float32Array(n);
    const q: Record<string, number[]> = {};
    for (const k of [...GROUND_PARAMS, 'cargo']) q[k] = [k === 'cargo' ? cargo : k === 'wear' ? 0.8 : k === 'loadF' || k === 'loadR' ? 1 : 0];
    for (let i = 0; i < n; i += 128) {
      if (i === Math.round((0.1 * RATE) / 128) * 128) node.port.onmessage({ data: { blow: kind, mag } });
      node.process([], [[air.subarray(i, i + 128)], [str.subarray(i, i + 128)]], q);
    }
    return air;
  }
  /** How much of `a` is near `hz` (within the few hundredths each piece's speed is varied by): the most at any one frequency there. */
  const power = (a: Float32Array, hz: number): number => {
    let most = 0;
    for (let f = hz * 0.93; f <= hz * 1.07; f += 10) most = Math.max(most, goertzel(a, f));
    return most;
  };
  /** How much of `a` is at `hz` (Goertzel over the whole). */
  const goertzel = (a: Float32Array, hz: number): number => {
    const w = (2 * Math.PI * hz) / RATE;
    let s1 = 0;
    let s2 = 0;
    for (let i = 0; i < a.length; i++) {
      const s0 = a[i] + 2 * Math.cos(w) * s1 - s2;
      s2 = s1;
      s1 = s0;
    }
    return Math.sqrt(s1 * s1 + s2 * s2 - 2 * Math.cos(w) * s1 * s2) / a.length;
  };

  it('a touch is the thud alone; a hard one adds the bang and the rattle; a very hard one with a load adds the load', () => {
    const touch = hitBy('bump', 0.2, 1);
    expect(power(touch, 5200)).toBeLessThan(1e-4);
    expect(power(touch, 7000)).toBeLessThan(1e-4);
    const hard = hitBy('bump', 0.6, 1);
    expect(power(hard, 5200)).toBeGreaterThan(1e-3);
    expect(power(hard, 7000)).toBeGreaterThan(1e-3);
    expect(power(hard, 9500)).toBeLessThan(1e-4);
    const slam = hitBy('landing', 1.3, 1);
    expect(power(slam, 9500)).toBeGreaterThan(1e-3);
    expect(power(slam, 5200)).toBeGreaterThan(power(hard, 5200));
    // Nothing in the back: no load jumping.
    expect(power(hitBy('landing', 1.3, 0), 9500)).toBeLessThan(1e-4);
    // A knock on a stone is not a hit on her stops.
    expect(power(hitBy('knock', 1.3, 1), 5200)).toBeLessThan(1e-4);
  });

  it('a new truck still bangs and rattles on a hard hit (change set 296: "you should still get knocks and bumps")', () => {
    const node = load(GROUND, { seed: 77 });
    node.port.onmessage({ data: { samples: SETS } });
    const n = Math.round((1.5 * RATE) / 128) * 128;
    const air = new Float32Array(n);
    const str = new Float32Array(n);
    const q: Record<string, number[]> = {};
    for (const k of [...GROUND_PARAMS, 'cargo', 'loose']) q[k] = [k === 'loadF' || k === 'loadR' ? 1 : 0];
    for (let i = 0; i < n; i += 128) {
      if (i === Math.round((0.1 * RATE) / 128) * 128) node.port.onmessage({ data: { blow: 'bump', mag: 0.8 } });
      node.process([], [[air.subarray(i, i + 128)], [str.subarray(i, i + 128)]], q);
    }
    expect(power(air, 5200)).toBeGreaterThan(1e-3);
    expect(power(air, 7000)).toBeGreaterThan(5e-4);
  });

  it('without the recordings, the thud is still there (the computed one)', () => {
    const a = hitBy('bump', 1, 1, null);
    expect(rms(a)).toBeGreaterThan(1e-4);
    expect(finite(a)).toBe(true);
  });
});

describe('a part on her not bolted down (change set 296: the owner, "you should get some kind of noises")', () => {
  /** `seconds` driven over rough ground at `speed` m/s with `loose` of her unbolted; `kind`/`mag`: a blow at 1 s. */
  function drive(loose: number, rough: number, speed: number, seed = 31, blow: { kind: string; mag: number } | null = null): Float32Array {
    const node = load(GROUND, { seed });
    node.port.onmessage({ data: { samples: SETS } });
    const n = Math.round((3 * RATE) / 128) * 128;
    const air = new Float32Array(n);
    const str = new Float32Array(n);
    const q: Record<string, number[]> = {};
    const p: Record<string, number> = { loose, rough, speed, wear: 0, loadF: 1, loadR: 1 };
    for (const k of [...GROUND_PARAMS, 'cargo', 'loose']) q[k] = [p[k] ?? 0];
    for (let i = 0; i < n; i += 128) {
      if (blow && i === Math.round(RATE / 128) * 128) node.port.onmessage({ data: { blow: blow.kind, mag: blow.mag } });
      node.process([], [[air.subarray(i, i + 128)], [str.subarray(i, i + 128)]], q);
    }
    return air;
  }
  const at = (a: Float32Array, hz: number): number => {
    let most = 0;
    for (let f = hz * 0.93; f <= hz * 1.07; f += 10) {
      const w = (2 * Math.PI * f) / RATE;
      let s1 = 0;
      let s2 = 0;
      for (let i = 0; i < a.length; i++) {
        const s0 = a[i] + 2 * Math.cos(w) * s1 - s2;
        s2 = s1;
        s1 = s0;
      }
      most = Math.max(most, Math.sqrt(s1 * s1 + s2 * s2 - 2 * Math.cos(w) * s1 * s2) / a.length);
    }
    return most;
  };

  it('rattles as she goes, the more the rougher and the more of her is loose; bolted, nothing of it', () => {
    // (The rattle's recording is the test set's 7 kHz note.)
    expect(at(drive(0, 0.4, 5), 7000)).toBeLessThan(1e-5);
    const some = at(drive(0.3, 0.4, 5), 7000);
    const door = at(drive(1, 0.4, 5), 7000);
    expect(some).toBeGreaterThan(1e-4);
    expect(door).toBeGreaterThan(some);
    expect(at(drive(1, 0.05, 5), 7000)).toBeLessThan(door);
    // Standing still, it is quiet.
    expect(at(drive(1, 0, 0), 7000)).toBeLessThan(1e-5);
    expect(finite(drive(1, 1, 15))).toBe(true);
  });

  it('slams on a hard hit: the bang is louder with a part loose', () => {
    const tight = at(drive(0, 0, 0, 5, { kind: 'bump', mag: 0.7 }), 5200);
    const loose = at(drive(1, 0, 0, 5, { kind: 'bump', mag: 0.7 }), 5200);
    expect(loose).toBeGreaterThan(tight * 1.3);
  });
});
