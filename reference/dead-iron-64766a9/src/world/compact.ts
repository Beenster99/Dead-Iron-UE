import { CONFIG } from '../config';
import { barnBench } from './barnPlan';
import type { Made } from './generate';
import type { Region } from './region';

/**
 * THE COMPACT GLEN (owner, 26 Nov 2026: "I'd rather have more detail in a smaller map";
 * "interesting, challenging journeys to get to these wrecks and to be able to recover them";
 * docs/COMPACT_ESTATES_PLAN.md). One DESIGNED map, 1.44 km square: Glen Luath.
 *
 * The design, in the order it is made here:
 *   1. THE WATER. A river through the middle from west to east, with a gorge and a fall half
 *      way; a side burn down a glen from the north; a burn tumbling from a tarn in a hollow on
 *      the south side. Each is a line with its valley floor's height along it.
 *   2. THE LAND, fitted to the water (as an estate's is: world/generate.ts): flat by the water,
 *      steepening away from it; the gorge's walls; knolls; the tarn's hollow; then unevenness
 *      at every size down to the grid's metre.
 *   3. THE ROUTES, in three classes (CONFIG.compact: `road`, `track`, `line`):
 *        - the ESTATE ROAD, for a lorry with a trailer: wide, gentle, a strong bridge, and
 *          level LANDINGS where a trailer can stand. The long way round;
 *        - TRUCK TRACKS, for a truck alone: narrower, steeper, fords, rough stretches;
 *        - SCOUT LINES: two wheel marks over the ground much as it lies, steep, tight between
 *          trees, squeezed between boulders: the short way to go and look at a wreck.
 *      Nothing forbids a big truck a scout line: its width, its pitches and its bends do.
 *   4. TECHNICAL GROUND on the tracks and lines, in PITCHES with easy ground between (rock
 *      ledges, holes under one wheel at a time, rock gardens, roots, ruts, washouts, camber,
 *      slabs), each shaped every half metre: where a pitch lies the ground's drawing tile
 *      holds FINE heights (Region.fine), which the wheels read.
 *   5. WHAT STANDS THERE: the barn and its yard at the low east end, woods (close to a scout
 *      line, well back from the road), boulders, the old mill by the fall, a shieling, a bothy
 *      by the tarn, and three trucks in trouble, each with a road landing, a truck track and
 *      a scout line toward her.
 *
 * Everything here is worked out from fixed numbers: the same map every time, for everyone.
 */
const K = CONFIG.compact;
type P2 = [number, number];
type ClassId = 'road' | 'track' | 'line';

const sstep = (t: number): number => {
  const c = Math.max(0, Math.min(1, t));
  return c * c * (3 - 2 * c);
};
const mix = (r: readonly number[], t: number): number => r[0] + (r[1] - r[0]) * t;
const clamp = (v: number, a: number, b: number): number => Math.max(a, Math.min(b, v));

/** A repeatable number 0..1 from whole numbers. */
function hash(a: number, b: number, c = 0): number {
  let h = Math.imul(a | 0, 374761393) ^ Math.imul(b | 0, 668265263) ^ Math.imul((c | 0) + 7919, 2147483647);
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}
/** Smooth random values 0..1 over the plane, in patches `period` m across. */
function noise(x: number, z: number, period: number, salt: number): number {
  const fx = x / period;
  const fz = z / period;
  const ix = Math.floor(fx);
  const iz = Math.floor(fz);
  const u = sstep(fx - ix);
  const v = sstep(fz - iz);
  return (hash(ix, iz, salt) * (1 - u) + hash(ix + 1, iz, salt) * u) * (1 - v) + (hash(ix, iz + 1, salt) * (1 - u) + hash(ix + 1, iz + 1, salt) * u) * v;
}

/** A smooth curve through the points (Catmull-Rom), as points `step` m apart; `values` (one a point) carried along it. */
function curve(ctrl: P2[], step: number, values?: number[]): { pts: P2[]; vals: number[] } {
  const dense: P2[] = [];
  const dv: number[] = [];
  const at = (i: number): P2 => ctrl[clamp(i, 0, ctrl.length - 1)];
  for (let i = 0; i < ctrl.length - 1; i++) {
    const [p0, p1, p2, p3] = [at(i - 1), at(i), at(i + 1), at(i + 2)];
    const len = Math.hypot(p2[0] - p1[0], p2[1] - p1[1]);
    const n = Math.max(2, Math.ceil(len / 0.5));
    for (let k = 0; k < n; k++) {
      const t = k / n;
      const f = (a: number, b: number, c: number, d: number): number => 0.5 * (2 * b + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (-a + 3 * b - 3 * c + d) * t * t * t);
      dense.push([f(p0[0], p1[0], p2[0], p3[0]), f(p0[1], p1[1], p2[1], p3[1])]);
      if (values) dv.push(values[i] + (values[i + 1] - values[i]) * t);
    }
  }
  dense.push(ctrl[ctrl.length - 1]);
  if (values) dv.push(values[values.length - 1]);
  // Points `step` m apart along it.
  const pts: P2[] = [dense[0]];
  const vals: number[] = values ? [dv[0]] : [];
  let carry = 0;
  for (let i = 1; i < dense.length; i++) {
    const a = dense[i - 1];
    const b = dense[i];
    const l = Math.hypot(b[0] - a[0], b[1] - a[1]);
    if (l < 1e-9) continue;
    let d = step - carry;
    while (d <= l) {
      pts.push([a[0] + ((b[0] - a[0]) * d) / l, a[1] + ((b[1] - a[1]) * d) / l]);
      if (values) vals.push(dv[i - 1] + ((dv[i] - dv[i - 1]) * d) / l);
      d += step;
    }
    carry = l - (d - step);
  }
  return { pts, vals };
}

/**
 * A way's height along it from the ground's (`raw`, a point every `step` m): evened over
 * `smooth` m, then held to its steepest `grade`; where `pin` holds a number the way is kept at
 * exactly that height (a join, a bridge's deck, a ford's bed).
 */
function profileOf(raw: number[], pin: Float32Array, smooth: number, grade: number, step = 1): Float32Array {
  const N = raw.length;
  const g = grade * step;
  let p = Float32Array.from(raw);
  const hold = (): void => {
    for (let i = 0; i < N; i++) if (!Number.isNaN(pin[i])) p[i] = pin[i];
  };
  hold();
  {
    // Evened: a running mean over `smooth` m (shorter toward its ends and its pinned points).
    const sum = new Float64Array(N + 1);
    for (let i = 0; i < N; i++) sum[i + 1] = sum[i] + p[i];
    const next = new Float32Array(N);
    const pins: number[] = [0];
    for (let i = 1; i < N - 1; i++) if (!Number.isNaN(pin[i])) pins.push(i);
    pins.push(N - 1);
    let k = 0;
    for (let i = 0; i < N; i++) {
      while (k < pins.length - 2 && pins[k + 1] <= i) k++;
      const w = Math.max(0, Math.min(Math.round(smooth / step / 2), i - pins[k], pins[k + 1] - i));
      next[i] = (sum[i + w + 1] - sum[i - w]) / (2 * w + 1);
    }
    p = next;
    hold();
  }
  // Held to its grade: eased from both ways, many times over, the pinned points kept.
  for (let pass = 0; pass < 60; pass++) {
    const f = Float32Array.from(p);
    const b = Float32Array.from(p);
    for (let i = 1; i < N; i++) f[i] = Number.isNaN(pin[i]) ? clamp(f[i], f[i - 1] - g, f[i - 1] + g) : pin[i];
    for (let i = N - 2; i >= 0; i--) b[i] = Number.isNaN(pin[i]) ? clamp(b[i], b[i + 1] - g, b[i + 1] + g) : pin[i];
    for (let i = 0; i < N; i++) p[i] = (f[i] + b[i]) / 2;
  }
  // (Last, so that it holds everywhere: one pass makes no step steeper than the grade; then it
  // is kept within what the pinned points allow, each reached at that grade from either side.)
  for (let i = 1; i < N; i++) p[i] = clamp(p[i], p[i - 1] - g, p[i - 1] + g);
  const up = new Float32Array(N).fill(1e9);
  const lo = new Float32Array(N).fill(-1e9);
  for (let i = 0; i < N; i++) {
    if (!Number.isNaN(pin[i])) up[i] = lo[i] = pin[i];
    if (i > 0) {
      up[i] = Math.min(up[i], up[i - 1] + g);
      lo[i] = Math.max(lo[i], lo[i - 1] - g);
    }
  }
  for (let i = N - 2; i >= 0; i--) {
    up[i] = Math.min(up[i], up[i + 1] + g);
    lo[i] = Math.max(lo[i], lo[i + 1] - g);
  }
  for (let i = 0; i < N; i++) p[i] = lo[i] > up[i] ? (lo[i] + up[i]) / 2 : clamp(p[i], lo[i], up[i]);
  return p;
}

// ---- THE DESIGN: Glen Luath ------------------------------------------------------------------
// (x east, z south, metres from the map's middle. Heights in metres.)

/** The burns: their lines with the valley floor's height at each point; the flat floor's half-width; the channel's half-width and depth; the water's depth. */
const BURNS: { name: string; pts: [number, number, number][]; floor: number; half: number; depth: number; water: number; current: number }[] = [
  {
    name: 'river',
    pts: [[-790, -70, 47], [-600, -125, 43.5], [-430, -60, 41], [-270, 50, 39], [-130, 55, 37.5], [-40, 15, 36], [5, -18, 28.5], [70, -62, 26.5], [170, -92, 24.5], [300, -25, 22], [430, 85, 19.5], [570, 112, 17.5], [790, 60, 14]],
    floor: 56,
    half: 4.6,
    depth: 1.7,
    water: K.water.river,
    current: K.water.current[0],
  },
  {
    name: 'allt',
    pts: [[-95, -790, 104], [-150, -640, 90], [-225, -500, 77], [-305, -370, 64], [-360, -240, 52.5], [-405, -130, 44.5], [-430, -60, 41]],
    floor: 9,
    half: 2.2,
    depth: 0.75,
    water: K.water.side,
    current: K.water.current[1],
  },
  {
    name: 'tarn burn',
    pts: [[155, 372, 83], [178, 300, 71], [222, 210, 54], [268, 110, 37], [300, 30, 25.5], [300, -25, 22]],
    floor: 5,
    half: 1.6,
    depth: 0.6,
    water: K.water.side,
    current: K.water.current[1],
  },
];
/** The gorge: along the river between these x (its walls full height in the middle part). */
const GORGE = { from: -150, full: [-100, 95] as const, to: 150 };
/** Knolls (and hollows, with a negative height): where, how high, how far across. */
const KNOLLS: [number, number, number, number][] = [
  [-150, 268, 24, 105], // the wooded knoll south of the gorge
  [232, -345, 30, 115], // Creag Mhor, the look-out north of the river
  [-520, 330, 20, 150],
  [470, -250, 16, 130],
  [-560, -420, 18, 140],
  [20, 560, 14, 120],
];
/** The tarn in its hollow. */
const TARN = { x: 150, z: 425, r: 34, floor: 83.5, bowl: 78 };
/** The barn (its open front faces north, to the road) and the yard in front of it. */
const BARN = { x: 548, z: 236, yaw: 0 };
const YARD = { x: 548, z: 205 };

/** The routes: class, name, and the points it goes through. Made in this order: a later one starts from an earlier one's built height. */
const ROUTES: { id: string; cls: ClassId; name: string; pts: P2[] }[] = [
  {
    id: 'road',
    cls: 'road',
    name: 'Estate road',
    // The yard, west along the south bank, over the gorge's south shoulder, down to the strath, over the stone bridge, to Glenfoot.
    pts: [[650, 196], [548, 196], [440, 178], [330, 172], [215, 150], [110, 150], [20, 172], [-70, 168], [-165, 150], [-270, 142], [-380, 108], [-480, 42], [-548, -40], [-560, -132], [-520, -196], [-440, -212], [-352, -196], [-318, -214]],
  },
  {
    id: 'shelf',
    cls: 'track',
    name: 'Shelf track',
    // Off the road east of the tarn burn, a ford below the fall, then west along the shelf above the gorge to Glenfoot.
    pts: [[330, 172], [352, 110], [362, 40], [345, -40], [300, -110], [225, -165], [130, -200], [30, -212], [-70, -232], [-170, -238], [-250, -226], [-318, -214]],
  },
  {
    id: 'glen',
    cls: 'track',
    name: 'Allt Dubh track',
    // From Glenfoot up the side glen's east bank to the shieling and its head.
    pts: [[-318, -214], [-300, -290], [-262, -370], [-205, -440], [-172, -520], [-120, -590], [-92, -660]],
  },
  {
    id: 'tarn',
    cls: 'track',
    name: 'Tarn track',
    // Off the road west of the tarn burn, by zigzags up to the tarn.
    pts: [[215, 150], [160, 205], [95, 262], [60, 330], [100, 372], [70, 428], [102, 462]],
  },
  {
    id: 'falls',
    cls: 'line',
    name: 'Falls line',
    // Off the road at the gorge's shoulder, down to the river above the fall, through it, and up a gully to the shelf track.
    pts: [[-70, 168], [-100, 118], [-112, 70], [-104, 44], [-98, 10], [-112, -60], [-104, -140], [-70, -232]],
  },
  {
    id: 'creag',
    cls: 'line',
    name: 'Creag line',
    // Off the shelf track, over Creag Mhor, and along the high ground to look down on the shieling.
    pts: [[225, -165], [232, -250], [215, -338], [130, -420], [30, -470], [-70, -500], [-172, -520]],
  },
  {
    id: 'burn',
    cls: 'line',
    name: 'Burn line',
    // Straight up beside the tarn burn, and in it: the short way to the tarn.
    pts: [[160, 205], [205, 262], [186, 318], [150, 365], [102, 400], [70, 428]],
  },
  {
    id: 'wood',
    cls: 'line',
    name: 'Knoll wood line',
    // Off the road, over the wooded knoll and down to the strath: through the trees.
    pts: [[20, 172], [-60, 232], [-150, 262], [-250, 232], [-330, 160], [-380, 108]],
  },
  {
    id: 'moss',
    cls: 'line',
    name: 'Moss line',
    // Off the road onto the moss by the river, to the bogged truck.
    pts: [[-480, 42], [-430, 18], [-390, 6]],
  },
];
/** Level gravel landings beside the estate road (a trailer can stand and be loaded): where along the road (m), which side (+1 left), its name. */
const LANDINGS: { at: number; side: number; name: string }[] = [
  { at: 300, side: -1, name: 'Tarn foot landing' },
  { at: 560, side: 1, name: 'Fall landing' },
  { at: 1120, side: -1, name: 'Moss landing' },
  { at: 1625, side: -1, name: 'Glenfoot landing' },
];
/** Bogs: where, how far across. */
const BOGS: [number, number, number][] = [
  [-392, 2, 26],
  [-600, 10, 34],
  [455, 20, 30],
  [-250, -330, 16],
];
/** The trucks in trouble. */
const WRECKS = {
  bogged: { x: -392, z: 2, yaw: 2.2 },
  rolled: { x: 42, z: -196, yaw: 1.5 },
  lost: { x: -160, z: -527, yaw: 0.9 },
};

/** The technical pitches as made: for the map, the tests and the test steps. */
export const COMPACT_PITCHES: { route: string; cls: ClassId; kind: string; from: number; to: number; hard: number }[] = [];
/** The routes as made (points a metre apart, with the built height at each). */
export const COMPACT_ROUTES: { id: string; cls: ClassId; name: string; pts: P2[]; profile: Float32Array; raw: number[] }[] = [];

// ---- THE TECHNICAL GROUND'S SHAPES -------------------------------------------------------------
/**
 * What a pitch adds to the ground's height `s` m along it and `t` m to the left of the way's
 * middle (`L` its length, `hard` 0 to 1, `salt` its own number). Each is a thing a driver has
 * to pick a line through, at the size of a wheel.
 */
function stamp(kind: string, s: number, t: number, L: number, hard: number, salt: number): number {
  const ST = K.stamps;
  if (kind === 'ledges') {
    // Rock steps: each a riser across the way, askew (one wheel meets it first), the ground
    // easing back to the way's own line before the next.
    const rise = mix(ST.ledges.rise, hard);
    let h = 0;
    for (let j = 0; 1.5 + j * ST.ledges.run < L - 1.5; j++) {
      const skew = (hash(salt, j, 1) - 0.5) * 0.9;
      const u = s - (1.5 + j * ST.ledges.run) - t * skew - 0.35 * Math.sin(t * 1.7 + j);
      if (u > 0) h += rise * (0.75 + 0.5 * hash(salt, j, 2)) * (sstep(u / 0.3) - clamp(u / (ST.ledges.run - 0.4), 0, 1));
    }
    return h;
  }
  if (kind === 'holes') {
    // Holes under one wheel line and then the other: a wheel drops in, the diagonal one lifts.
    const W = ST.holes;
    let h = 0;
    for (let j = 0; 1.6 + j * W.pitch < L - 1.2; j++) {
      const r = Math.hypot(s - (1.6 + j * W.pitch), t - (j % 2 ? 1 : -1) * W.line);
      if (r < W.radius) h = Math.min(h, (-mix(W.depth, hard) * (0.8 + 0.4 * hash(salt, j, 3)) * (1 + Math.cos((Math.PI * r) / W.radius))) / 2);
    }
    return h;
  }
  if (kind === 'rocks') {
    // A rock garden: rounded rocks set in the ground.
    const R = ST.rocks;
    let h = 0;
    const count = Math.floor(L / R.each);
    for (let j = 0; j < count; j++) {
      const rs = 1 + hash(salt, j, 4) * (L - 2);
      const rt = (hash(salt, j, 5) * 2 - 1) * (K.lane - 0.3);
      const rr = mix(R.radius, hash(salt, j, 6));
      const r = Math.hypot(s - rs, t - rt);
      if (r < rr) h = Math.max(h, (mix(R.height, hard) * (0.6 + 0.4 * hash(salt, j, 7)) * (1 + Math.cos((Math.PI * r) / rr))) / 2);
    }
    return h;
  }
  if (kind === 'roots') {
    // Roots across the way, each at its own angle.
    const G = ST.roots;
    let h = 0;
    for (let j = 0; 1.2 + j * G.pitch < L - 1; j++) {
      const lean = (hash(salt, j, 8) - 0.5) * 1.1;
      const u = (s - (1.2 + j * G.pitch) - t * lean) / (G.width / 2);
      if (Math.abs(u) < 1) h = Math.max(h, mix(G.height, hard) * (0.7 + 0.6 * hash(salt, j, 9)) * Math.sqrt(1 - u * u));
    }
    return h;
  }
  if (kind === 'ruts') {
    // Two deep wheel ruts wandering along the way, deeper and shallower by turns, a ridge between.
    const depth = mix(ST.ruts.depth, hard);
    const wander = 0.35 * Math.sin(s * 0.21 + salt);
    const g = (o: number): number => Math.exp(-(((t - wander - o) / 0.42) ** 2));
    const along = 0.45 + 0.55 * (0.5 + 0.5 * Math.sin(s * 0.55 + salt * 1.3));
    const other = 0.45 + 0.55 * (0.5 + 0.5 * Math.sin(s * 0.47 + salt * 2.1 + 2));
    return -depth * (g(0.86) * along + g(-0.86) * other) + depth * 0.25 * Math.exp(-(((t - wander) / 0.45) ** 2));
  }
  if (kind === 'washout') {
    // A gully the water has cut across the way, at an angle, stones in its bottom.
    const W = ST.washout;
    const u = Math.abs(s - L / 2 - t * 0.5) / (W.width / 2);
    if (u >= 1) return 0;
    const cobble = (noise(s * 3, t * 3, 1, salt) - 0.5) * 0.24;
    return -mix(W.depth, hard) * (1 - u) * (1 - 0.35 * u) + cobble * (1 - u);
  }
  if (kind === 'camber') {
    // The way tilted across, with a rock rib or two on the low side to hold her.
    const tilt = mix(ST.camber.tilt, hard) * (salt % 2 ? 1 : -1);
    return t * tilt * sstep(s / 4) * sstep((L - s) / 4);
  }
  if (kind === 'slabs') {
    // Rock slabs, each lying at its own tilt: steps where they meet.
    const B = ST.slabs;
    const j = Math.floor(s / B.length);
    const u = s - (j + 0.5) * B.length;
    const tilt = mix(B.tilt, hard);
    return t * (hash(salt, j, 10) * 2 - 1) * tilt + u * (hash(salt, j, 11) * 2 - 1) * tilt * 0.5 + (hash(salt, j, 12) - 0.5) * 0.25 * hard;
  }
  if (kind === 'tussocks') {
    // Hummocks of the moss, one under each wheel in turn.
    const T = ST.tussocks;
    const cs = Math.round(s / T.pitch);
    const ct = Math.round(t / T.pitch);
    let h = 0;
    for (let a = cs - 1; a <= cs + 1; a++)
      for (let b = ct - 1; b <= ct + 1; b++) {
        const r = Math.hypot(s - (a + (hash(a, b, salt) - 0.5) * 0.7) * T.pitch, t - (b + (hash(b, a, salt + 1) - 0.5) * 0.7) * T.pitch) / 0.62;
        if (r < 1) h = Math.max(h, mix(T.height, hard) * (0.6 + 0.4 * hash(a, b, salt + 2)) * (1 - r * r));
      }
    return h;
  }
  return 0;
}

export function compactGlen(): { region: Region; made: Made } {
  const S = K.size;
  const cell = K.cell;
  const half = S / 2;
  const n = Math.round(S / cell) + 1;
  const at = (c: number, r: number): number => r * n + c;
  const colOf = (x: number): number => clamp(Math.round((x + half) / cell), 0, n - 1);
  const rowOf = (z: number): number => clamp(Math.round((z + half) / cell), 0, n - 1);

  // ---- 1. the water ----------------------------------------------------------------------------
  interface BurnPt {
    x: number;
    z: number;
    bed: number;
    burn: number;
    floor: number;
    gorge: number;
  }
  const burnPts: BurnPt[] = [];
  const burnLines = BURNS.map((b, k) => {
    const c = curve(b.pts.map(([x, z]) => [x, z] as P2), 4, b.pts.map((p) => p[2]));
    c.pts.forEach(([x, z], i) => {
      const g = k === 0 ? sstep((x - GORGE.from) / (GORGE.full[0] - GORGE.from)) * sstep((GORGE.to - x) / (GORGE.to - GORGE.full[1])) : 0;
      // (In the gorge the river has no flat floor to speak of.)
      burnPts.push({ x, z, bed: c.vals[i], burn: k, floor: b.floor * (1 - 0.9 * g), gorge: g });
    });
    return c;
  });

  // ---- 2. the land, fitted to the water: first its big shape on a coarse grid --------------------
  const cc = K.coarse;
  const m = Math.round(S / cc) + 1;
  const coarse = new Float32Array(m * m);
  const outC = new Float32Array(m * m);
  for (let r = 0; r < m; r++) {
    for (let c = 0; c < m; c++) {
      const x = -half + c * cc;
      const z = -half + r * cc;
      // The burns near here: how far the nearest is; and their beds' heights, their floors' widths
      // and the gorge blended (the nearer a burn the more it counts, very strongly: beside a burn
      // the ground is its own; between two, neither's width nor wall ends at a line).
      let d = Infinity;
      let floor = 0;
      let weight = 0;
      let wide = 0;
      let gorge = 0;
      for (const b of burnPts) {
        const q = (b.x - x) * (b.x - x) + (b.z - z) * (b.z - z);
        if (q < d) d = q;
        const w = 1 / (q * q + 4e3);
        floor += b.bed * w;
        wide += b.floor * w;
        gorge += b.gorge * w;
        weight += w;
      }
      d = Math.sqrt(d);
      floor /= weight;
      const near = { floor: wide / weight, gorge: gorge / weight };
      const out = Math.max(0, d - near.floor);
      outC[r * m + c] = out;
      const top = mix(K.hill, noise(x, z, 620, 1));
      const reach = mix(K.reach, noise(x, z, 430, 2));
      const side = top * (1 - Math.exp(-Math.pow(out / reach, 1.25)));
      const wall = near.gorge * K.gorge.height * sstep(out / K.gorge.run);
      const lumps = ((noise(x, z, 210, 3) - 0.5) * 2 + (noise(x, z, 105, 4) - 0.5) + (noise(x, z, 52, 5) - 0.5) * 0.5) * K.lumps * Math.min(1, out / K.lumpsFrom);
      let h = floor + side + wall + lumps;
      for (const [kx, kz, kh, kr] of KNOLLS) h += kh * Math.exp(-((x - kx) ** 2 + (z - kz) ** 2) / (kr * kr * 0.36)) * Math.min(1, out / 40);
      // The tarn's hollow: a level floor, a back wall to the south of it.
      const tr = Math.hypot(x - TARN.x, z - TARN.z);
      const bowl = 1 - sstep((tr - TARN.r - 14) / 46);
      h = h * (1 - bowl) + TARN.floor * bowl;
      h += 20 * sstep((tr - 70) / 50) * sstep((190 - tr) / 70) * sstep((z - TARN.z + 20) / 60);
      coarse[r * m + c] = h;
    }
  }
  // (Rounded off a little: the sum of "nearest burn" terms has creases where two burns' sides meet.)
  {
    const was = Float32Array.from(coarse);
    for (let r = 1; r < m - 1; r++)
      for (let c = 1; c < m - 1; c++) {
        const far = Math.min(1, outC[r * m + c] / 30);
        let sum = 0;
        for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) sum += was[(r + j) * m + c + i];
        coarse[r * m + c] = was[r * m + c] * (1 - far) + (sum / 9) * far;
      }
  }
  // THE LAND MADE TO CARRY THE ROAD AND THE TRACKS: along each, the land's big shape is eased
  // toward the way's own line over a broad band (`terrace` m to either side), as a road follows a
  // river terrace or an old shoreline. So the built way needs only small cuts and banks, not a
  // trench through a hillside. Scout lines are not eased: they take the ground as it lies.
  for (const route of ROUTES) {
    const C = K[route.cls];
    if (!C.terrace) continue;
    const pts = curve(route.pts, 3).pts;
    const bil = (x: number, z: number): number => {
      const fx = clamp((x + half) / cc, 0, m - 1.001);
      const fz = clamp((z + half) / cc, 0, m - 1.001);
      const ix = Math.floor(fx);
      const iz = Math.floor(fz);
      const u = fx - ix;
      const v = fz - iz;
      return (coarse[iz * m + ix] * (1 - u) + coarse[iz * m + ix + 1] * u) * (1 - v) + (coarse[(iz + 1) * m + ix] * (1 - u) + coarse[(iz + 1) * m + ix + 1] * u) * v;
    };
    const raw = pts.map(([x, z]) => bil(x, z));
    const pin = new Float32Array(pts.length).fill(NaN);
    pin[0] = raw[0];
    const p = profileOf(raw, pin, C.smooth * 3, C.grade * 0.75, 3);
    const span = Math.ceil(C.terrace / cc);
    const best = new Map<number, [number, number]>();
    pts.forEach(([px, pz], i) => {
      const c0 = Math.round((px + half) / cc);
      const r0 = Math.round((pz + half) / cc);
      for (let r = Math.max(0, r0 - span); r <= Math.min(m - 1, r0 + span); r++)
        for (let c = Math.max(0, c0 - span); c <= Math.min(m - 1, c0 + span); c++) {
          const d = Math.hypot(-half + c * cc - px, -half + r * cc - pz);
          const was = best.get(r * m + c);
          if (d < C.terrace && (!was || d < was[0])) best.set(r * m + c, [d, p[i]]);
        }
    });
    // (Not across the water: a burn's own floor stays its own.)
    for (const [k, [d, h]] of best) coarse[k] += (h - coarse[k]) * (1 - sstep(d / C.terrace)) * Math.min(1, outC[k] / 12 + 0.25);
  }
  /** The coarse grid's value at a point, on a smooth curve through it (Catmull-Rom both ways). */
  const smoothAt = (grid: Float32Array, x: number, z: number): number => {
    const fx = clamp((x + half) / cc, 0, m - 1);
    const fz = clamp((z + half) / cc, 0, m - 1);
    const ix = Math.min(m - 2, Math.floor(fx));
    const iz = Math.min(m - 2, Math.floor(fz));
    const tx = fx - ix;
    const tz = fz - iz;
    const g = (i: number, j: number): number => grid[clamp(j, 0, m - 1) * m + clamp(i, 0, m - 1)];
    const cr = (a: number, b: number, c: number, d: number, t: number): number => 0.5 * (2 * b + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (-a + 3 * b - 3 * c + d) * t * t * t);
    const row = (j: number): number => cr(g(ix - 1, j), g(ix, j), g(ix + 1, j), g(ix + 2, j), tx);
    return cr(row(iz - 1), row(iz), row(iz + 1), row(iz + 2), tz);
  };

  // Then every grid point: the big shape, and unevenness at every size down to the grid's own.
  const H = new Float32Array(n * n);
  const out1 = new Float32Array(n * n);
  for (let r = 0; r < n; r++) {
    for (let c = 0; c < n; c++) {
      const x = -half + c * cell;
      const z = -half + r * cell;
      const out = Math.max(0, smoothAt(outC, x, z));
      out1[at(c, r)] = out;
      const open = Math.min(1, out / 45);
      const rough = (noise(x, z, 28, 6) - 0.5) * 2 * K.rough[0] + (noise(x, z, 9, 7) - 0.5) * 2 * K.rough[1] + (noise(x, z, 3.1, 8) - 0.5) * 2 * K.rough[2];
      H[at(c, r)] = smoothAt(coarse, x, z) + rough * (0.15 + 0.85 * open);
    }
  }
  // Rock on the steep ground: where the land's big shape is steep, ribs and blocks of it.
  for (let r = 1; r < n - 1; r++) {
    for (let c = 1; c < n - 1; c++) {
      const x = -half + c * cell;
      const z = -half + r * cell;
      const slope = Math.hypot(smoothAt(coarse, x + 3, z) - smoothAt(coarse, x - 3, z), smoothAt(coarse, x, z + 3) - smoothAt(coarse, x, z - 3)) / 6;
      const crag = sstep((slope - 0.42) / 0.25);
      if (crag > 0) H[at(c, r)] += crag * K.crag * (Math.abs(noise(x, z, 7, 9) - 0.5) * 4 - 0.6 + (noise(x, z, 2.4, 10) - 0.5) * 0.7);
    }
  }

  /** The ground's height at a point, between the grid's points (as the game reads it). */
  const heightAt = (x: number, z: number): number => {
    const fc = clamp((x + half) / cell, 0, n - 1.0001);
    const fr = clamp((z + half) / cell, 0, n - 1.0001);
    const c = Math.floor(fc);
    const r = Math.floor(fr);
    const u = fc - c;
    const v = fr - r;
    const h00 = H[at(c, r)];
    const h10 = H[at(c + 1, r)];
    const h01 = H[at(c, r + 1)];
    const h11 = H[at(c + 1, r + 1)];
    if (u + v <= 1) return h00 + u * (h10 - h00) + v * (h01 - h00);
    return h11 + (1 - u) * (h01 - h11) + (1 - v) * (h10 - h11);
  };

  // The channels cut into the valley floor; and how far each grid point is from water's edge.
  const water = new Float32Array(n * n).fill(1e6);
  const waterBurn = new Int8Array(n * n).fill(-1);
  {
    const carve = new Float32Array(n * n);
    burnLines.forEach((line, k) => {
      const B = BURNS[k];
      const reach = B.half + 14;
      for (const [px, pz] of curve(line.pts, 1).pts) {
        for (let r = Math.max(0, rowOf(pz - reach)); r <= Math.min(n - 1, rowOf(pz + reach)); r++)
          for (let c = Math.max(0, colOf(px - reach)); c <= Math.min(n - 1, colOf(px + reach)); c++) {
            const d = Math.hypot(-half + c * cell - px, -half + r * cell - pz);
            if (d > reach) continue;
            const i = at(c, r);
            if (d - B.half < water[i]) {
              water[i] = d - B.half;
              waterBurn[i] = k;
            }
            // (Its banks a metre and a half back from the water's edge; its bed stony and uneven.)
            carve[i] = Math.max(carve[i], B.depth * (1 - sstep((d - B.half + 0.6) / 2.1)));
          }
      }
    });
    // (The tarn too is water.)
    for (let r = rowOf(TARN.z - TARN.r - 14); r <= rowOf(TARN.z + TARN.r + 14); r++)
      for (let c = colOf(TARN.x - TARN.r - 14); c <= colOf(TARN.x + TARN.r + 14); c++) {
        const d = Math.hypot(-half + c * cell - TARN.x, -half + r * cell - TARN.z) - TARN.r;
        const i = at(c, r);
        if (d < water[i]) water[i] = d;
        // Its bed shelving from the shore.
        if (d < 4) H[i] = Math.min(H[i], TARN.floor - 0.1 - 1.6 * sstep((4 - d) / 18));
      }
    for (let i = 0; i < n * n; i++) if (carve[i] > 0) H[i] -= carve[i] * (0.92 + 0.16 * hash(i % n, Math.floor(i / n), 13));
  }
  /** The water's surface at a burn's channel as designed: its bed's lowest ground there, plus its depth. */
  const surfaceNear = (x: number, z: number, k: number): number => {
    let low = Infinity;
    for (let j = -2; j <= 2; j++) for (let i = -2; i <= 2; i++) low = Math.min(low, H[at(colOf(x + i), rowOf(z + j))]);
    return low + BURNS[k].water;
  };

  // ---- 3. the routes ---------------------------------------------------------------------------
  const soft = new Float32Array(n * n);
  const surface = new Uint8Array(n * n);
  // The open ground's softness, from the lie of the land: firm on a slope, wetter on the level and by the water.
  for (let r = 1; r < n - 1; r++) {
    for (let c = 1; c < n - 1; c++) {
      const i = at(c, r);
      const slope = Math.hypot(H[i + 1] - H[i - 1], H[i + n] - H[i - n]) / (2 * cell);
      const x = -half + c * cell;
      const z = -half + r * cell;
      let s = 0.1 + 0.2 * (1 - sstep(slope / 0.09)) + 0.16 * (1 - sstep(out1[i] / 30)) + 0.12 * (noise(x, z, 38, 14) - 0.5);
      if (water[i] < 0) s = 0.22;
      for (const [bx, bz, br] of BOGS) s = Math.max(s, K.bog * (1 - sstep((Math.hypot(x - bx, z - bz) - br * 0.55) / (br * 0.45))));
      soft[i] = clamp(s, 0.03, 1);
    }
  }
  /** How far each grid point is from the middle of the nearest route, and that route's class (0 road, 1 track, 2 line). */
  const wayDist = new Float32Array(n * n).fill(1e6);
  const wayClass = new Int8Array(n * n).fill(-1);
  const CLS: ClassId[] = ['road', 'track', 'line'];
  const bridges: NonNullable<Region['bridges']> = [];
  const fords: NonNullable<Region['fords']> = [];
  const made: { id: string; cls: ClassId; name: string; pts: P2[]; profile: Float32Array; open: Uint8Array; raw: number[] }[] = [];
  const nearest = new Float32Array(n * n);
  const nearI = new Int32Array(n * n);
  for (const route of ROUTES) {
    const C = K[route.cls];
    const pts = curve(route.pts, 1).pts;
    const N = pts.length;
    // Its height along it: the ground's, evened over `smooth` m, then held to its steepest grade.
    const raw = pts.map(([x, z]) => heightAt(x, z));
    const pin = new Float32Array(N).fill(NaN);
    // Where an end leaves an earlier way, it keeps that way's built height until it is clear of
    // its bench (so the join is level and the earlier way's edge is not cut about); an end
    // out on the open ground is free.
    const joins = [false, false];
    for (const [e, step] of [[0, 1], [N - 1, -1]] as const) {
      for (let i = e, q = 0; q < 12; i += step, q++) {
        const g = at(colOf(pts[i][0]), rowOf(pts[i][1]));
        if (wayClass[g] < 0 || wayDist[g] > K[CLS[wayClass[g]]].half + 0.6) break;
        pin[i] = raw[i];
        joins[e ? 1 : 0] = true;
      }
    }
    /** Points of the way over a channel that is left open under a bridge (not built on). */
    const open = new Uint8Array(N);
    // Where it crosses water: a bridge (the road over the river), or a ford with so much water left over it.
    for (let i = 1; i < N - 1; i++) {
      const g = at(colOf(pts[i][0]), rowOf(pts[i][1]));
      if (water[g] >= 0) continue;
      let j = i;
      while (j < N - 1 && water[at(colOf(pts[j][0]), rowOf(pts[j][1]))] < 0) j++;
      const k = waterBurn[g];
      const mid = pts[Math.floor((i + j) / 2)];
      const yaw = Math.atan2(-(pts[j][0] - pts[i][0]), -(pts[j][1] - pts[i][1]));
      // (The estate road never fords: a bridge over the river, a short one over a burn.)
      if (route.cls === 'road') {
        const a = Math.max(1, i - 4);
        const b = Math.min(N - 2, j + 3);
        const deck = Math.max(raw[a], raw[b]) + 0.35;
        for (let q = a - 10; q <= b + 10; q++) if (q > 0 && q < N - 1) pin[q] = deck;
        for (let q = a; q <= b; q++) open[q] = 1;
        // (The deck laps 3 m onto each bank: the channel's edge lies askew to the road, and a wide lorry's wheel would find it before a deck that ended square at it.)
        const [da, db] = [Math.max(1, a - 3), Math.min(N - 2, b + 3)];
        bridges.push({ id: `bridge-${bridges.length}`, x0: pts[da][0], z0: pts[da][1], y0: deck, x1: pts[db][0], z1: pts[db][1], y1: deck, width: 2 * C.half + 0.5, limit: 40 });
      } else {
        const level = surfaceNear(mid[0], mid[1], k) - Math.min(BURNS[k].water, K.water.ford[route.cls]);
        for (let q = i - 1; q <= j; q++) pin[q] = level;
        fords.push({ x: mid[0], z: mid[1], yaw, burn: k });
      }
      i = j;
    }
    const p = profileOf(raw, pin, C.smooth, C.grade);
    // Built into the ground: each grid point near it, by its nearest point of the way.
    const reach = C.half + C.shoulder + 10;
    nearest.fill(1e6);
    for (let i = 0; i < N; i++) {
      const [px, pz] = pts[i];
      for (let r = Math.max(0, rowOf(pz - reach)); r <= Math.min(n - 1, rowOf(pz + reach)); r++)
        for (let c = Math.max(0, colOf(px - reach)); c <= Math.min(n - 1, colOf(px + reach)); c++) {
          const d = Math.hypot(-half + c * cell - px, -half + r * cell - pz);
          const g = at(c, r);
          if (d < nearest[g]) {
            nearest[g] = d;
            nearI[g] = i;
          }
        }
    }
    for (let g = 0; g < n * n; g++) {
      const d = nearest[g];
      if (d > reach) continue;
      const i = nearI[g];
      // (What was built before stays as built: nothing of this way's is laid in an earlier way's lane, and
      // less and less of it across that way's shoulder. Where they join, this one starts at the other's height.)
      const kept = wayClass[g] < 0 ? 0 : 1 - sstep((wayDist[g] - K[CLS[wayClass[g]]].half) / K[CLS[wayClass[g]]].shoulder);
      if (d < wayDist[g]) {
        wayDist[g] = d;
        wayClass[g] = CLS.indexOf(route.cls);
      }
      // (Under a bridge the channel is left as it is.)
      if (open[i]) continue;
      const cut = Math.abs(H[g] - p[i]);
      // (Fully built for its first metres from a join, whatever its class: out of the other way's cutting or down off its bank.)
      const fromJoin = Math.min(joins[0] ? i : 1e6, joins[1] ? N - 1 - i : 1e6);
      const strength = C.strength + (1 - C.strength) * (1 - sstep((fromJoin - 8) / 14));
      const blend = (1 - sstep((d - C.half) / (C.shoulder + C.batter * cut))) * strength * (1 - kept);
      if (blend <= 0) continue;
      H[g] += (p[i] - H[g]) * blend;
      if (d <= C.half + 0.4) {
        if (C.soft !== null) soft[g] = water[g] < 0 ? 0.14 : Math.min(soft[g], C.soft);
        // (A track through a bog is still the bog's.)
        if (C.surface) surface[g] = C.surface;
      }
    }
    made.push({ id: route.id, cls: route.cls, name: route.name, pts, profile: p, open, raw });
  }
  COMPACT_ROUTES.length = 0;
  COMPACT_ROUTES.push(...made.map(({ id, cls, name, pts, profile, raw }) => ({ id, cls, name, pts, profile, raw })));
  const road = made[0];

  // Level pads: the barn and its yard, the landings, under each building.
  const pads: { x: number; z: number; yaw: number; hx: number; hz: number; h: number; gravel: boolean }[] = [];
  /** Levels a rectangle (half-sizes `hx` across, `hz` deep, turned `yaw`) to height `h`, blended into the ground over `margin` m. */
  const level = (x: number, z: number, yaw: number, hx: number, hz: number, h: number, gravel: boolean, margin = 4, keep = true): void => {
    pads.push({ x, z, yaw, hx, hz, h, gravel });
    const reach = Math.hypot(hx, hz) + margin + 1;
    for (let r = rowOf(z - reach); r <= rowOf(z + reach); r++)
      for (let c = colOf(x - reach); c <= colOf(x + reach); c++) {
        const ox = -half + c * cell - x;
        const oz = -half + r * cell - z;
        const lx = ox * Math.cos(yaw) - oz * Math.sin(yaw);
        const lz = ox * Math.sin(yaw) + oz * Math.cos(yaw);
        const o = Math.max(Math.abs(lx) - hx, Math.abs(lz) - hz, 0);
        if (o > margin + 1) continue;
        const g = at(c, r);
        // (A pad beside a way leaves the way's own lane as built, and meets it across its shoulder.)
        const lane = !keep || wayClass[g] < 0 ? 0 : 1 - sstep((wayDist[g] - K[CLS[wayClass[g]]].half) / K[CLS[wayClass[g]]].shoulder);
        const b = (1 - sstep((o - 1) / margin)) * (1 - lane);
        H[g] += (h - H[g]) * b;
        if (o <= 1 && lane < 0.5) {
          soft[g] = 0.04;
          if (gravel) surface[g] = 1;
          wayDist[g] = Math.min(wayDist[g], 0);
        }
      }
  };
  const padOn = (x: number, z: number, grow = 0): boolean => pads.some((p) => Math.abs(x - p.x) < Math.max(p.hx, p.hz) + grow && Math.abs(z - p.z) < Math.max(p.hx, p.hz) + grow);
  const BN = CONFIG.made.barn;
  const yardH = heightAt(YARD.x, 196);
  level(BARN.x, BARN.z - 9, 0, BN.width / 2 + 3, BN.depth / 2 + 12, yardH, true, 6, false);
  /** A point `off` m to the left of a way at `i`, and the way's heading there. */
  const beside = (pts: P2[], i: number, off: number): { x: number; z: number; yaw: number } => {
    const a = pts[clamp(i - 2, 0, pts.length - 1)];
    const b = pts[clamp(i + 2, 0, pts.length - 1)];
    const l = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1;
    const dx = (b[0] - a[0]) / l;
    const dz = (b[1] - a[1]) / l;
    const [x, z] = pts[clamp(i, 0, pts.length - 1)];
    // (Her left, going along it: (dz, -dx).)
    return { x: x + dz * off, z: z - dx * off, yaw: Math.atan2(-dx, -dz) };
  };
  const places: Region['places'] = [];
  const landings: { x: number; z: number; name: string }[] = [];
  for (const L of LANDINGS) {
    const i = Math.min(road.pts.length - 3, L.at);
    const q = beside(road.pts, i, L.side * (K.road.half + K.landing[1] + 0.5));
    level(q.x, q.z, q.yaw, K.landing[1], K.landing[0], road.profile[i], true, 5);
    landings.push({ x: q.x, z: q.z, name: L.name });
    places.push({ x: q.x, z: q.z, name: L.name });
  }
  const buildings: Region['buildings'] = [];
  const build = (kind: Region['buildings'][number]['kind'], x: number, z: number, yaw: number): void => {
    const [w, d] = CONFIG.scenery.footprint[kind];
    level(x, z, yaw, w / 2 + 1, d / 2 + 1, heightAt(x, z), false, 3);
    buildings.push({ kind, x, z, yaw });
  };
  build('ruin', -128, 92, 0.5); // the old mill above the fall
  build('ruin', -136, -530, 2.2); // the shieling
  build('bothy', 118, 470, 2.6); // by the tarn
  build('hut', -300, -232, 1.2); // Glenfoot
  build('house', 600, 168, 0.1); // by the yard
  build('cairn', 222, -345, 0);
  build('cairn', -150, 268, 0);

  // ---- 4. the technical ground: pitches along the tracks and lines, shaped every `fine` m --------
  const FK = Math.round(cell / K.fine);
  const TC = K.tile;
  const across = Math.ceil((n - 1) / TC);
  const FS = TC * FK + 1;
  const detail: (Float32Array | null)[] = new Array(across * across).fill(null);
  const dnear: (Float32Array | null)[] = new Array(across * across).fill(null);
  /** The detail kept at a fine point (global fine col, row), in every tile that shares the point; the nearest way's wins. */
  const put = (gc: number, gr: number, d: number, value: number): void => {
    const t0c = Math.floor(gc / (TC * FK));
    const t0r = Math.floor(gr / (TC * FK));
    for (const tr of gr % (TC * FK) === 0 ? [t0r - 1, t0r] : [t0r])
      for (const tc of gc % (TC * FK) === 0 ? [t0c - 1, t0c] : [t0c]) {
        if (tc < 0 || tr < 0 || tc >= across || tr >= across) continue;
        const k = tr * across + tc;
        if (!detail[k]) {
          detail[k] = new Float32Array(FS * FS);
          dnear[k] = new Float32Array(FS * FS).fill(1e6);
        }
        const i = (gr - tr * TC * FK) * FS + (gc - tc * TC * FK);
        if (d < dnear[k]![i]) {
          dnear[k]![i] = d;
          detail[k]![i] = value;
        }
      }
  };
  COMPACT_PITCHES.length = 0;
  const squeezes: [number, number, number, number][] = [];
  made.forEach((route, ri) => {
    const C = K[route.cls];
    if (!C.kinds.length) return;
    const N = route.pts.length;
    /** Clear of what must stay as built: a ford or bridge, a pad, another way's junction. */
    const clear = (i: number): boolean => {
      const [x, z] = route.pts[clamp(i, 0, N - 1)];
      const g = at(colOf(x), rowOf(z));
      return water[g] > 7 && !padOn(x, z, 6);
    };
    let s = 16 + mix(C.rest, hash(ri, 0, 20)) * 0.4;
    let turn = Math.floor(hash(ri, 1, 21) * C.kinds.length);
    for (let j = 0; s < N - 24; j++) {
      const len = Math.round(mix(C.pitch, hash(ri, j, 22)));
      const from = Math.round(s);
      const to = from + len;
      let ok = to < N - 14;
      for (let i = from - 4; ok && i <= to + 4; i += 2) ok = clear(i);
      // (Not where another way joins or crosses this one.)
      for (const other of made) {
        if (!ok || other === route) continue;
        for (const e of [other.pts[0], other.pts[other.pts.length - 1]]) for (let i = from; ok && i <= to; i += 3) if (Math.hypot(route.pts[i][0] - e[0], route.pts[i][1] - e[1]) < 9) ok = false;
      }
      if (!ok) {
        s += 12;
        continue;
      }
      const kind = route.id === 'moss' ? 'tussocks' : C.kinds[turn++ % C.kinds.length];
      const hard = mix(C.hard, hash(ri, j, 23));
      COMPACT_PITCHES.push({ route: route.id, cls: route.cls, kind, from, to, hard });
      const salt = ri * 131 + j * 17 + 5;
      const bare = (K.bare as Record<string, number>)[kind] ?? 0;
      const reach = K.lane + K.laneFade;
      for (let i = from; i <= to; i++) {
        const [px, pz] = route.pts[i];
        const a = route.pts[Math.max(0, i - 1)];
        const b = route.pts[Math.min(N - 1, i + 1)];
        const l = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1;
        const dx = (b[0] - a[0]) / l;
        const dz = (b[1] - a[1]) / l;
        const c0 = Math.round((px + half) / K.fine);
        const r0 = Math.round((pz + half) / K.fine);
        const span = Math.ceil(reach / K.fine);
        for (let gr = Math.max(0, r0 - span); gr <= Math.min((n - 1) * FK, r0 + span); gr++)
          for (let gc = Math.max(0, c0 - span); gc <= Math.min((n - 1) * FK, c0 + span); gc++) {
            const ox = -half + gc * K.fine - px;
            const oz = -half + gr * K.fine - pz;
            const d = Math.hypot(ox, oz);
            if (d > reach) continue;
            // (Along the way from the pitch's start, and to its left: (dz, -dx).)
            const sAt = i - from + ox * dx + oz * dz;
            const t = ox * dz - oz * dx;
            const fade = (1 - sstep((Math.abs(t) - K.lane) / K.laneFade)) * sstep((sAt + 0.5) / 1.5) * sstep((len - sAt + 0.5) / 1.5);
            put(gc, gr, d, fade > 0 ? stamp(kind, clamp(sAt, 0, len), clamp(t, -K.lane, K.lane), len, hard, salt) * fade : 0);
            // (Worked ground shows: bare rock or earth where the pitch is, so it is seen coming and its shapes are shaded.)
            if (bare && fade > 0.5 && gc % FK === 0 && gr % FK === 0) surface[at(gc / FK, gr / FK)] = bare;
          }
      }
      // (A mud hole in the ruts; a scout line's squeeze between two boulders after its pitch.)
      if (route.cls === 'line' && j % 2 === 0 && route.id !== 'moss') {
        const q = Math.min(N - 6, to + 7);
        if (clear(q)) for (const side of [-1, 1]) {
          const b = beside(route.pts, q, side * (K.squeeze / 2 + K.squeezeRock * 0.85));
          squeezes.push([Math.round(b.x * 100) / 100, Math.round(b.z * 100) / 100, K.squeezeRock, 1.0 + 0.5 * hash(ri, j, 24 + side)]);
        }
      }
      s = to + mix(C.rest, hash(ri, j, 25));
    }
  });
  // Each fine tile: the grid's own triangles between its points, plus the detail. Then the grid's
  // points take the fine heights they coincide with (so the two agree wherever both are read).
  const fineTiles: (Float32Array | null)[] = detail.map((d, k) => {
    if (!d) return null;
    const tc = k % across;
    const tr = Math.floor(k / across);
    const t = new Float32Array(FS * FS);
    for (let r = 0; r < FS; r++)
      for (let c = 0; c < FS; c++) t[r * FS + c] = heightAt(-half + tc * TC * cell + c * K.fine, -half + tr * TC * cell + r * K.fine) + d[r * FS + c];
    return t;
  });
  fineTiles.forEach((t, k) => {
    if (!t) return;
    const tc = k % across;
    const tr = Math.floor(k / across);
    for (let r = 0; r <= TC; r++)
      for (let c = 0; c <= TC; c++) {
        const gc = tc * TC + c;
        const gr = tr * TC + r;
        if (gc < n && gr < n) H[at(gc, gr)] = t[r * FK * FS + c * FK];
      }
  });

  // ---- 5. what stands there --------------------------------------------------------------------
  // Boulders: the squeezes; below the crags; in the gorge and the burns' beds.
  const rocks: Region['rocks'] = [...squeezes];
  for (let k = 0; k < 2600 && rocks.length < 420; k++) {
    const x = (hash(k, 1, 30) - 0.5) * (S - 60);
    const z = (hash(k, 2, 30) - 0.5) * (S - 60);
    const g = at(colOf(x), rowOf(z));
    const slope = Math.hypot(heightAt(x + 4, z) - heightAt(x - 4, z), heightAt(x, z + 4) - heightAt(x, z - 4)) / 8;
    const inBurn = water[g] < 1.5 && water[g] > -3 && hash(k, 3, 30) < 0.5;
    const scree = slope > 0.3 && slope < 0.62 && hash(k, 4, 30) < 0.55;
    if (!inBurn && !scree) continue;
    const r = 0.5 + 1.3 * hash(k, 5, 30) ** 2;
    if (wayDist[g] < [5, 3.4, 2.3][Math.max(0, wayClass[g])] + r || padOn(x, z, 5)) continue;
    rocks.push([Math.round(x * 10) / 10, Math.round(z * 10) / 10, Math.round(r * 100) / 100, Math.round(r * (0.9 + 0.6 * hash(k, 6, 30)) * 100) / 100]);
  }
  // The woods: thick in the gorge, the side glen and on the knoll, thin on the strath and the tops.
  const trees: Region['trees'] = [];
  const T = K.trees;
  // (How far each 16 m square is from any way: the woods are thick where you drive and thinner out of sight.)
  const FW = 16;
  const fn = Math.ceil(S / FW);
  const farOf = new Float32Array(fn * fn).fill(1e6);
  const fr = Math.ceil((T.near + T.fade) / FW) + 1;
  for (const r of made)
    for (let i = 0; i < r.pts.length; i += 8) {
      const [px, pz] = r.pts[i];
      const c0 = Math.floor((px + half) / FW);
      const r0 = Math.floor((pz + half) / FW);
      for (let rr = Math.max(0, r0 - fr); rr <= Math.min(fn - 1, r0 + fr); rr++)
        for (let cc = Math.max(0, c0 - fr); cc <= Math.min(fn - 1, c0 + fr); cc++) {
          const d = Math.hypot(-half + (cc + 0.5) * FW - px, -half + (rr + 0.5) * FW - pz);
          if (d < farOf[rr * fn + cc]) farOf[rr * fn + cc] = d;
        }
    }
  for (let gz = -half + 8; gz < half - 8; gz += T.spacing) {
    for (let gx = -half + 8; gx < half - 8; gx += T.spacing) {
      const x = gx + (hash(gx, gz, 31) - 0.5) * T.spacing * 0.9;
      const z = gz + (hash(gx, gz, 32) - 0.5) * T.spacing * 0.9;
      const g = at(colOf(x), rowOf(z));
      const h = H[g];
      if (h > T.treeLine || water[g] < 2.2 || padOn(x, z, 4)) continue;
      const clearOf = wayClass[g] < 0 ? 0 : K[CLS[wayClass[g]]].clear;
      if (wayDist[g] < clearOf) continue;
      let want = noise(x, z, 170, 33) * 0.6 + noise(x, z, 60, 34) * 0.4;
      // (More by the gorge, in the side glen and on the wooded knoll; less on the wet strath and high up.)
      want += 0.3 * Math.exp(-((x - 0) ** 2 + (z - 10) ** 2) / (220 * 220)) + 0.28 * Math.exp(-((x + 150) ** 2 + (z - 268) ** 2) / (130 * 130)) + 0.25 * Math.exp(-((x + 290) ** 2 + (z + 400) ** 2) / (190 * 190));
      want -= 0.3 * sstep((h - 95) / 30) + (soft[g] > 0.5 ? 0.5 : 0) + 0.18 * (1 - sstep(out1[g] / 30));
      // (A scout line's own trees: close in beside it wherever there is wood at all.)
      if (wayClass[g] === 2 && wayDist[g] < 6) want += 0.12;
      const away = farOf[clamp(Math.floor((z + half) / FW), 0, fn - 1) * fn + clamp(Math.floor((x + half) / FW), 0, fn - 1)];
      want -= T.thin * sstep((away - T.near) / T.fade);
      if (want < T.cover) continue;
      const slope = Math.hypot(heightAt(x + 2, z) - heightAt(x - 2, z), heightAt(x, z + 2) - heightAt(x, z - 2)) / 4;
      if (slope > T.steep) continue;
      if (Math.hypot(x - WRECKS.rolled.x, z - WRECKS.rolled.z) < 9 || Math.hypot(x - WRECKS.lost.x, z - WRECKS.lost.z) < 8) continue;
      trees.push([Math.round(x * 10) / 10, Math.round(z * 10) / 10, Math.round((0.75 + 0.6 * hash(gx, gz, 35)) * 100) / 100]);
    }
  }
  // Bushes by the tracks and the water; reeds on the moss and round the tarn.
  const bushes: Region['bushes'] = [];
  for (let k = 0; k < 9000 && bushes.length < 1500; k++) {
    const x = (hash(k, 1, 40) - 0.5) * (S - 30);
    const z = (hash(k, 2, 40) - 0.5) * (S - 30);
    const g = at(colOf(x), rowOf(z));
    const reed = soft[g] > 0.55 || (water[g] > 0 && water[g] < 3);
    const offWay = wayDist[g] > K[CLS[Math.max(0, wayClass[g])]].half + 1.2;
    const byWay = offWay && wayDist[g] < 9;
    // (Nothing grows in a way's own lane, a bridge's deck included.)
    if ((!reed && !byWay) || !offWay || water[g] < 0 || padOn(x, z, 2)) continue;
    bushes.push([Math.round(x * 10) / 10, Math.round(z * 10) / 10, Math.round((0.7 + 0.8 * hash(k, 3, 40)) * 100) / 100, reed ? 1 : 0]);
  }
  // Posts to winch from by the moss (no tree stands in a bog).
  const anchors: Region['anchors'] = [];
  for (const [x, z] of [[-372, 32], [-420, 30], [-368, -24], [-430, -22]] as P2[]) anchors.push({ id: `post-${anchors.length + 1}`, kind: 'post', x, z });

  // The water as the game reads it: each burn's line every 5 m with its surface's height.
  const streams: Region['streams'] = burnLines.map((line, k) => {
    const pts = curve(line.pts, 5).pts.filter(([x, z]) => Math.abs(x) < half - 3 && Math.abs(z) < half - 3);
    const bed = pts.map(([x, z]) => {
      let low = Infinity;
      for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) low = Math.min(low, heightAt(x + i, z + j));
      return low;
    });
    // (A ford's gravel or a pitch is not the bed: never above the lower of its neighbours up and down the burn.)
    const even = bed.map((_, i) => Math.min(...bed.slice(Math.max(0, i - 3), i + 4).filter((_, q, a) => q === 0 || q === a.length - 1 || true)));
    const level = even.map((_, i) => {
      const near = even.slice(Math.max(0, i - 1), i + 2);
      return near.reduce((a, b) => a + b, 0) / near.length + BURNS[k].water;
    });
    return { pts, width: BURNS[k].half, surface: level, depth: BURNS[k].water, current: BURNS[k].current };
  });

  const softness = new Uint8Array(n * n);
  for (let i = 0; i < n * n; i++) softness[i] = Math.round(clamp(soft[i], 0, 1) * 255);

  const ring = (x: number, z: number, k: number): { x: number; z: number; r: number } => ({ x: x + (hash(k, 1, 50) - 0.5) * K.ring * 0.5, z: z + (hash(k, 2, 50) - 0.5) * K.ring * 0.5, r: K.ring / 2 });
  const tarnPlace = made.find((r) => r.id === 'tarn')!;
  const finish = tarnPlace.pts[tarnPlace.pts.length - 1];
  places.push(
    { x: 0, z: -20, name: 'Luath Falls' },
    { x: -128, z: 92, name: 'The old mill' },
    { x: -136, z: -530, name: 'The shieling' },
    { x: TARN.x, z: TARN.z, name: 'Lochan Dubh' },
    { x: 232, z: -345, name: 'Creag Mhor' },
    { x: -150, z: 268, name: 'Knoll wood' },
    { x: -392, z: 30, name: 'The moss' },
    ...bridges.map((b) => ({ x: (b.x0 + b.x1) / 2, z: (b.z0 + b.z1) / 2, name: `bridge ${b.limit} t` })),
    ...fords.filter((f) => f.burn === 0).map((f) => ({ x: f.x, z: f.z, name: 'ford' })),
  );

  const region: Region = {
    id: 'glen',
    name: 'Glen Luath',
    sizeX: S,
    sizeZ: S,
    cell,
    nx: n,
    nz: n,
    heights: H,
    fine: { cell: K.fine, tile: TC, across, tiles: fineTiles },
    softCell: cell,
    softNx: n,
    softNz: n,
    softness,
    surface,
    bareSoft: false,
    seaLevel: null,
    anchors,
    signs: [],
    gates: [{ x: 606, z: 196, yaw: Math.PI / 2, width: 6.5 }],
    trees,
    start: { x: YARD.x - 10, z: YARD.z + 3, yaw: 0 },
    bench: barnBench(BARN),
    shed: null,
    barn: BARN,
    lost: { ...WRECKS.lost, find: 'hill', seen: ring(WRECKS.lost.x, WRECKS.lost.z, 1) },
    jobs: [
      { id: 'truck-bogged', kind: 'bogged', ...WRECKS.bogged, roll: 0, seen: ring(WRECKS.bogged.x, WRECKS.bogged.z, 2), note: 'one bogged on the moss' },
      { id: 'truck-rolled', kind: 'rolled', ...WRECKS.rolled, roll: Math.PI / 2, seen: ring(WRECKS.rolled.x, WRECKS.rolled.z, 3), note: 'one went off the shelf' },
    ],
    rocks,
    buildings,
    ways: made.filter((r) => r.cls !== 'line').map((r) => r.pts),
    trails: made.filter((r) => r.cls === 'line').map((r) => ({ pts: r.pts, kind: 'shortcut' as const, name: r.name })),
    streams,
    fords,
    bridges,
    pois: [
      { kind: 'viewpoint', name: 'Creag Mhor', x: 222, z: -345, r: 18 },
      { kind: 'viewpoint', name: 'Knoll wood', x: -150, z: 268, r: 18 },
    ],
    tarns: [{ x: TARN.x, z: TARN.z, r: TARN.r, y: TARN.floor + 0.05 }],
    bushes,
    places,
    finish: { x: finish[0], z: finish[1], r: 16 },
    lanes: [],
    credits: '',
  };
  return { region, made: { region, seed: 1, route: road.pts, ways: made.map((r) => r.pts), burns: burnLines.map((l) => l.pts), landforms: [], hazards: [] } };
}
