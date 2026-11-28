import { CONFIG } from '../config';
import type { Anchor, Region } from './region';
import { barnBench } from './barnPlan';

/**
 * A MADE PLACE: an estate of hill country worked out from a seed number, not surveyed.
 * The same seed always gives the same estate, on any machine (so in a shared game only the
 * seed has to be agreed: it is the room's code).
 *
 * It is made design first, ground second (docs/PROCEDURAL_MAPS_STUDY.md: ground made from
 * random noise and given tracks afterwards has no valleys and no drivable lines):
 *
 *   1. THE BURNS. A main burn wanders across the estate from its high west end to its low
 *      east end, and a few side burns join it from the hills either side, each rising away
 *      from the join. These lines are the skeleton: everything drains to them.
 *   2. THE GROUND, fitted to the burns. The height of any point is the height of the burns'
 *      beds near it (blended between them), plus a rise that grows with its distance from
 *      the nearest burn (valley sides, steep at first and easing onto the tops), plus
 *      hillocks that fade to nothing at the water. Worked out on a coarse grid (25 m) and
 *      smoothed up to the game's 2.5 m grid, with a little fine roughness.
 *   3. THE TRACKS, found on the coarse grid as the cheapest way between places where a
 *      gradient over `maxGrade` costs dear (so they contour and hairpin like forest roads),
 *      then graded into the fine ground as level benches: the yard on the valley floor, a
 *      hill track up to the far gate and on to a top, and a valley track through the yard.
 *   4. SOFTNESS from the lie of the land (wet in dips and on flats and in the burns' beds,
 *      firm on slopes), with the slice's soft stretch and bog put on the hill track.
 *   5. WHAT STANDS THERE: the yard, shed and bench, gates, trees to winch from beside the
 *      tracks, plantation in blocks.
 *
 * Pure numbers in, plain data out: it runs in Node for the tests (tests/made.test.ts).
 */
const M = CONFIG.made;

/** A made place, and what the tests and the map need to know of its design. */
export interface Made {
  region: Region;
  seed: number;
  /** The slice's drive, yard to far gate: points a metre apart (x, z). */
  route: [number, number][];
  /** Every track, as points a metre apart. */
  ways: [number, number][][];
  /** The burns, as points (x, z). */
  burns: [number, number][][];
  /** The landforms put on the estate: what, where and how far across (m). */
  landforms: { kind: string; x: number; z: number; r: number }[];
  /** What lies on the track beyond the far gate: what, and where along the hill track (m from the yard). */
  hazards: { kind: string; at: number }[];
  /** (The long route only: docs/long-map-audit.md.) Its glen's axis, its gates with each way through as a line, and its side branches. */
  long?: {
    axis: [number, number][];
    gates: { kind: string; at: [number, number]; hard: number; lanes: { kind: string; pts: [number, number][]; depth?: number; length?: number }[] }[];
    branches: { kind: string; pts: [number, number][]; depth?: number }[];
  };
}

/** A small seeded random number generator (mulberry32): the same numbers for the same seed, everywhere. */
function random(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/** Smooth random values 0..1 over the plane, in patches `period` m across (the same for the same seed and `salt`). */
function noise(seed: number, salt: number, x: number, z: number, period: number): number {
  const fx = x / period;
  const fz = z / period;
  const ix = Math.floor(fx);
  const iz = Math.floor(fz);
  const at = (i: number, j: number): number => {
    let h = Math.imul(i, 374761393) ^ Math.imul(j, 668265263) ^ Math.imul(seed + salt * 7919, 2147483647);
    h = Math.imul(h ^ (h >>> 13), 1274126177);
    return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
  };
  let u = fx - ix;
  let v = fz - iz;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  return (at(ix, iz) * (1 - u) + at(ix + 1, iz) * u) * (1 - v) + (at(ix, iz + 1) * (1 - u) + at(ix + 1, iz + 1) * u) * v;
}

type P2 = [number, number];

/** What the paper map calls each landform and each thing on the track. */
const PLACE_NAMES: Record<string, string> = { peak: 'The peak', mesa: 'The table', crater: 'The crater', terraces: 'The steps', gorge: 'The gorge', rockfall: 'rockfall', washout: 'washed out', ditches: 'ditches', mire: 'mire' };

/** A line as points `step` m apart. */
function resample(pts: P2[], step = 1): P2[] {
  const out: P2[] = [pts[0]];
  let carry = 0;
  for (let i = 1; i < pts.length; i++) {
    const a = pts[i - 1];
    const b = pts[i];
    const L = Math.hypot(b[0] - a[0], b[1] - a[1]);
    if (L < 1e-9) continue;
    let d = step - carry;
    while (d <= L) {
      out.push([a[0] + ((b[0] - a[0]) * d) / L, a[1] + ((b[1] - a[1]) * d) / L]);
      d += step;
    }
    carry = L - (d - step);
  }
  return out;
}

/** A line with its corners rounded: each point the mean of those within `r` points of it (the ends stay put). */
function rounded(pts: P2[], r: number): P2[] {
  return pts.map((_, i) => {
    const k = Math.min(r, i, pts.length - 1 - i);
    let x = 0;
    let z = 0;
    for (let j = i - k; j <= i + k; j++) {
      x += pts[j][0];
      z += pts[j][1];
    }
    return [x / (2 * k + 1), z / (2 * k + 1)] as P2;
  });
}

export function generate(seed: number): Made {
  const rnd = random(seed);
  const between = (a: number, b: number): number => a + (b - a) * rnd();
  const S = M.size;
  const cell = M.cell;
  const n = Math.round(S / cell) + 1;
  const half = S / 2;

  // ---- 1. the burns --------------------------------------------------------------------------
  interface BurnPoint {
    x: number;
    z: number;
    bed: number;
    main: boolean;
    /** (The long route: the floor's half-width here, where it is not the usual.) */
    wide?: number;
  }
  const burnPts: BurnPoint[] = [];
  const burns: P2[][] = [];
  const B = M.burns;
  const zc = between(-0.12, 0.12) * S;
  const a1 = between(0.07, 0.13) * S;
  const l1 = between(650, 1000);
  const p1 = between(0, 6.28);
  const a2 = between(60, 140);
  const l2 = between(240, 380);
  const p2 = between(0, 6.28);
  const mainZ = (x: number): number => zc + a1 * Math.sin(x / l1 + p1) + a2 * Math.sin(x / l2 + p2);
  const westBed = between(B.westBed[0], B.westBed[1]);
  const mainBed = (x: number): number => B.eastBed + (westBed - B.eastBed) * Math.min(1, Math.max(0, (half - x) / S));
  const main: P2[] = [];
  // (The long route lays its own skeleton, below: no burns across the estate.)
  const LG = M.long;
  const LONG = LG.on;
  for (let x = -half - 150; x <= half + 150 && !LONG; x += 20) {
    main.push([x, mainZ(x)]);
    burnPts.push({ x, z: mainZ(x), bed: mainBed(x), main: true });
  }
  if (!LONG) burns.push(main);
  const sides = LONG ? 0 : Math.round(between(B.sides[0], B.sides[1]));
  for (let k = 0; k < sides; k++) {
    // Each joins the main burn somewhere along it, from one side or the other in turn.
    const jx = -half + ((k + 0.5 + between(-0.25, 0.25)) / sides) * S;
    const jz = mainZ(jx);
    const side = k % 2 ? 1 : -1;
    // Its heading up from the join: across the valley, leaning upstream (west).
    let heading = Math.atan2(side, -between(0.15, 0.6));
    const length = between(B.sideLength[0], B.sideLength[1]);
    const rise = between(B.sideRise[0], B.sideRise[1]);
    const wig = between(0.004, 0.009);
    const line: P2[] = [[jx, jz]];
    let x = jx;
    let z = jz;
    for (let s = 20; s <= length; s += 20) {
      heading += Math.sin(s * wig + k) * 0.035;
      x += Math.cos(heading) * 20;
      z += Math.sin(heading) * 20;
      line.push([x, z]);
      burnPts.push({ x, z, bed: mainBed(jx) + rise * s, main: false });
    }
    burns.push(line);
  }

  // ---- 1L. THE LONG ROUTE: the route first (CONFIG.made.long; docs/long-map-audit.md) -------------
  // The glen's AXIS is laid before anything: legs across the estate joined by wide bends, with
  // the height of the glen's floor at every metre of it. Its points are the skeleton the ground
  // is fitted to in stage 2 (as the burns are on an estate), so the glen is made round the
  // route. A river runs on the axis each side of the pass; the track runs beside it on one bank.
  // Then THE GATES are placed along it (each a set piece stamped into the ground in stage 4b):
  //   bar       a rock bar across the glen, with a notch for each way through (a LANE):
  //             `bog` a wallow between rock and trees; `ford` out over the river to the other
  //             bank and back; `rocks` steps up and over the bar; `ledge` across its face;
  //   crossing  the track changes bank: a long shallow line across the river and a short deep one;
  //   gully     a washout across the track: the built line straight down and up, a laid-back line round.
  // How hard each is (`hard`, 0 the first gate to 1 the last) rises along the route.
  const sstep = (v: number): number => {
    const t = Math.min(1, Math.max(0, v));
    return t * t * (3 - 2 * t);
  };
  const mix = (r: readonly number[], t: number): number => r[0] + (r[1] - r[0]) * t;
  interface LLane {
    kind: string;
    /** How far to the left of the axis its middle is, at a point of the axis (m). */
    off: (k: number) => number;
    pts: P2[];
    depth?: number;
    length?: number;
  }
  interface LGate {
    kind: 'bar' | 'crossing' | 'gully';
    /** Where along the axis (its index), and the stretch its lanes leave and rejoin the track over. */
    at: number;
    a: number;
    b: number;
    len: number;
    hard: number;
    barH: number;
    /** Which bank the track is on as it arrives (1 the left of the way it goes, -1 the right). */
    bank: number;
    lanes: LLane[];
  }
  let axis: P2[] = [];
  let axisBed: number[] = [];
  const lgates: LGate[] = [];
  const lbranches: { kind: string; pts: P2[]; depth?: number }[] = [];
  /** A point `off` m to the left of the axis at its index `k`. */
  const axisAt = (k: number, off: number): P2 => {
    const i = Math.min(axis.length - 2, Math.max(1, Math.round(k)));
    const dx = axis[i + 1][0] - axis[i - 1][0];
    const dz = axis[i + 1][1] - axis[i - 1][1];
    const l = Math.hypot(dx, dz) || 1;
    return [axis[i][0] + (dz / l) * off, axis[i][1] - (dx / l) * off];
  };
  /** Whether a river runs on the axis at `k`; which bank the track is on there; the track's own offset; the floor's half-width. */
  let hasRiver = (_k: number): boolean => false;
  let bankAt = (_k: number): number => 1;
  let mainOff = (_k: number): number => 0;
  if (LONG) {
    const len = between(LG.legLength[0], LG.legLength[1]);
    const gap = between(LG.legGap[0], LG.legGap[1]);
    const amp = between(LG.wiggle[0], LG.wiggle[1]);
    const wl = between(LG.wiggleLength[0], LG.wiggleLength[1]);
    const ph = between(0, 6.28);
    const turn = rnd() < 0.5 ? 1 : -1;
    const R = gap / 2;
    const z0 = ((LG.legs - 1) / 2) * gap;
    // (No wander near a leg's ends, so the bends join it cleanly.)
    const wig = (u: number, k: number): number => amp * Math.sin((u / wl) * 6.28 + ph + k * 1.7) * sstep(u / 220) * sstep((len - u) / 220);
    const ctrl: P2[] = [];
    for (let k = 0; k < LG.legs; k++) {
      const dir = k % 2 ? -1 : 1;
      const zk = z0 - k * gap;
      for (let u = 0; u <= len; u += 20) ctrl.push([dir * (u - len / 2) * turn, (zk + wig(u, k)) * turn]);
      if (k < LG.legs - 1) for (let a = 0.15; a < Math.PI - 0.1; a += 0.15) ctrl.push([dir * (len / 2 + R * Math.sin(a)) * turn, (zk - R + R * Math.cos(a)) * turn]);
    }
    axis = resample(rounded(resample(ctrl, 1), 12), 1);
    const N = axis.length;
    // The floor's height along it: up the home glen, the climb, the upper glen to the pass, and down beyond.
    const g = LG.grade;
    const gr = { glen: between(g.glen[0], g.glen[1]), climb: between(g.climb[0], g.climb[1]), upper: between(g.upper[0], g.upper[1]), down: between(g.down[0], g.down[1]) };
    {
      const raw: number[] = [];
      let h = 0;
      for (let k = 0; k < N; k++) {
        const f = k / (N - 1);
        raw.push(h);
        h += f >= LG.pass ? -gr.down : f < g.climbFrom ? gr.glen : f < g.climbTo ? gr.climb : gr.upper;
      }
      // (Eased over 160 m: the pass is a round top, and the grade changes gently.)
      let sum = 0;
      const pre = [0];
      for (const v of raw) pre.push((sum += v));
      axisBed = raw.map((_, k) => {
        const i0 = Math.max(0, k - 80);
        const i1 = Math.min(N - 1, k + 80);
        return B.eastBed + 30 + (pre[i1 + 1] - pre[i0]) / (i1 - i0 + 1);
      });
    }
    const ra = Math.round(LG.river[0] * (N - 1));
    const rb = Math.round(LG.river[1] * (N - 1));
    hasRiver = (k) => k <= ra || k >= rb;
    // The gates, in order along it.
    const GT = LG.gate;
    let bank = -1;
    const flips: number[] = [];
    const baseOff = (k: number, bk: number): number => bk * (LG.trackOff + (LG.startOff - LG.trackOff) * (1 - sstep((k - 140) / 180)));
    LG.gates.forEach((d, gi) => {
      const at = Math.round((d.at + between(-LG.jitter, LG.jitter)) * (N - 1));
      const hard = LG.gates.length > 1 ? gi / (LG.gates.length - 1) : 0;
      const bk = bank;
      if (d.kind === 'crossing') {
        const C = LG.crossing;
        const a = at - C.short - 30;
        const b = at + C.long + 10;
        lgates.push({ kind: 'crossing', at, a, b, len: C.long, hard, barH: 0, bank: bk, lanes: [
          { kind: 'shallow', off: (k) => bk * LG.trackOff * (1 - 2 * sstep((k - at) / C.long)), pts: [], depth: M.water.ford },
          { kind: 'deep', off: (k) => bk * LG.trackOff * (1 - 2 * sstep((k - (at - C.short - 20)) / C.short)), pts: [], depth: mix(C.deep, hard) },
        ] });
        flips.push(at + C.long / 2);
        bank = -bank;
        return;
      }
      let len = d.kind === 'gully' ? 20 : 2 * Math.round(between(GT.length[0], GT.length[1]) / 2);
      const a = at - len / 2 - GT.lead;
      const b = at + len / 2 + GT.lead;
      // (A washout's lanes swing out over the first part of the lead only, so they run straight across the whole gully, its long easy sides too.)
      const swingIn = d.kind === 'gully' ? GT.lead - (LG.gully.floor + LG.gully.depth[1] / LG.gully.easy + 2 - len / 2) : GT.lead;
      const bump = (k: number): number => sstep((k - a) / swingIn) * sstep((b - k) / swingIn);
      // (The first lane is the built track's and keeps its line; a ford is over on the other bank; the rest further from the river in turn.)
      let out = 0;
      const lanes: LLane[] = (d.kind === 'gully' ? ['direct', 'easy'] : d.lanes).map((kind, j) => {
        const to = kind === 'ledge' ? bk * (M.ground.bedMain[0] + LG.ledge.half + 5.4 - LG.trackOff) : j === 0 ? 0 : kind === 'ford' ? -bk * (2 * LG.trackOff + 4) : bk * GT.apart * ++out * (d.kind === 'gully' ? 0.6 : 1);
        return { kind, off: (k: number) => baseOff(k, bk) + to * bump(k), pts: [] };
      });
      lgates.push({ kind: d.kind, at, a, b, len, hard, barH: d.kind === 'bar' ? mix(GT.bar, hard) : 0, bank: bk, lanes });
    });
    bankAt = (k) => (flips.filter((f) => k > f).length % 2 ? 1 : -1);
    mainOff = (k) => {
      for (const gt of lgates) if (k >= gt.a && k <= gt.b) return gt.lanes[0].off(k);
      return baseOff(k, bankAt(k));
    };
    // THE SIDE BRANCHES (CONFIG.made.long.dead, .loop): each a line of its own with a floor that
    // climbs along it, added to the skeleton, so the ground makes a small glen round each.
    const side = (kind: string, pts: P2[], bedAt: (d: number) => number, wideAt: (d: number) => number): void => {
      const line = resample(pts, 1);
      for (let d = 10; d < line.length - 10; d += 20) burnPts.push({ x: line[d][0], z: line[d][1], bed: bedAt(d), main: false, wide: wideAt(d) });
      lbranches.push({ kind, pts: line });
    };
    {
      // The dead end: off the track on its own bank, away from the river, to a wreck at its head.
      const D = LG.dead;
      const k = Math.round((D.at + between(-LG.jitter, LG.jitter) * 0.5) * (N - 1));
      const p0 = axisAt(k, mainOff(k));
      const p1 = axisAt(k, mainOff(k) + bankAt(k));
      let heading = Math.atan2(p1[1] - p0[1], p1[0] - p0[0]);
      const length = between(D.length[0], D.length[1]);
      const lean = between(-D.lean, D.lean);
      const pts: P2[] = [p0];
      for (let d = 10; d <= length; d += 10) {
        heading += (lean * 10) / length;
        pts.push([pts[pts.length - 1][0] + Math.cos(heading) * 10, pts[pts.length - 1][1] + Math.sin(heading) * 10]);
      }
      side('dead', pts, (d) => axisBed[k] + Math.max(0, d - 40) * D.grade, (d) => (d < 60 ? D.mouth : d > length - 50 ? D.head : D.wide));
    }
    {
      // The loop: from the home glen's first leg over the ridge to its second, where that passes nearest.
      const O = LG.loop;
      const k1 = Math.round((O.at + between(-LG.jitter, LG.jitter) * 0.3) * (N - 1));
      let k2 = k1;
      let bd = Infinity;
      for (let k = k1 + 600; k < Math.min(N - 3, k1 + 2600); k += 5) {
        const d = Math.hypot(axis[k][0] - axis[k1][0], axis[k][1] - axis[k1][1]);
        // (On the next leg: where the glen runs back the other way, not round the bend.)
        if ((axis[k + 2][0] - axis[k][0]) * (axis[k1 + 2][0] - axis[k1][0]) + (axis[k + 2][1] - axis[k][1]) * (axis[k1 + 2][1] - axis[k1][1]) > -3.2) continue;
        if (d < bd) [bd, k2] = [d, k];
      }
      const p0 = axisAt(k1, mainOff(k1));
      const p1 = axisAt(k2, mainOff(k2));
      const L = Math.hypot(p1[0] - p0[0], p1[1] - p0[1]);
      const sway = (rnd() < 0.5 ? 1 : -1) * O.sway;
      const pts: P2[] = [];
      for (let u = 0; u <= 1.0001; u += 0.02) {
        const w = sway * Math.sin(u * 6.28);
        pts.push([p0[0] + (p1[0] - p0[0]) * u - ((p1[1] - p0[1]) / L) * w, p0[1] + (p1[1] - p0[1]) * u + ((p1[0] - p0[0]) / L) * w]);
      }
      const rise = axisBed[k2] - axisBed[k1];
      side('loop', pts, (d) => {
        const u = d / L;
        const [a, b] = O.stair;
        const easy = (1 - O.share) / (1 - (b - a));
        return axisBed[k1] + rise * (u < a ? u * easy : u < b ? a * easy + ((u - a) / (b - a)) * O.share : a * easy + O.share + (u - b) * easy);
      }, (d) => (d < 70 || d > L - 70 ? O.mouth : O.wide));
    }
    if (LG.hard.on) {
      // The hard branch: off the track straight across the river (a ford too deep for the
      // starting truck) and up a glen on the far side to an old depot.
      const D = LG.hard;
      const k = Math.round((D.at + between(-LG.jitter, LG.jitter) * 0.5) * (N - 1));
      const p0 = axisAt(k, mainOff(k));
      const p1 = axisAt(k, mainOff(k) - bankAt(k));
      let heading = Math.atan2(p1[1] - p0[1], p1[0] - p0[0]);
      const length = between(D.length[0], D.length[1]);
      const lean = between(-D.lean, D.lean);
      const pts: P2[] = [p0];
      for (let d = 10; d <= length; d += 10) {
        if (d > 70) heading += (lean * 10) / length;
        pts.push([pts[pts.length - 1][0] + Math.cos(heading) * 10, pts[pts.length - 1][1] + Math.sin(heading) * 10]);
      }
      side('hard', pts, (d) => axisBed[k] + Math.max(0, d - 80) * D.grade, (d) => (d < 90 ? D.mouth : d > length - 50 ? D.head : D.wide));
    }
    // The skeleton: a point every 20 m of the axis, and on straight out beyond each end to the
    // estate's edge (the glen has to drain somewhere). The floor is wider at the yard and at a gate.
    const wideAt = (k: number): number => {
      let w = M.ground.floorMain + (LG.startWide - M.ground.floorMain) * (1 - sstep((k - 200) / 160));
      // (Not at a washout: its trench has to run on into the glen's steep sides, or its ends could be driven round at their foot.)
      for (const gt of lgates) if (gt.kind !== 'gully') w = Math.max(w, M.ground.floorMain + (GT.wide - M.ground.floorMain) * sstep((k - gt.a) / 40) * sstep((gt.b - k) / 40));
      return w;
    };
    for (let k = 0; k < N; k += 20) burnPts.push({ x: axis[k][0], z: axis[k][1], bed: axisBed[k], main: true, wide: wideAt(k) });
    const lead = (end: number, sign: number, fall: number): P2[] => {
      const [x0, z0b] = axis[end];
      const [x1, z1] = axis[end - sign * 12];
      const l = Math.hypot(x0 - x1, z0b - z1) || 1;
      const out: P2[] = [];
      for (let d = 20; d <= 900; d += 20) {
        out.push([x0 + ((x0 - x1) / l) * d, z0b + ((z0b - z1) / l) * d]);
        burnPts.push({ x: out[out.length - 1][0], z: out[out.length - 1][1], bed: axisBed[end] - fall * d, main: true, wide: end ? M.ground.floorMain : LG.startWide });
      }
      return out;
    };
    // The two rivers: from the home glen's source down past the yard and out, and from beyond the pass down the far glen and out.
    burns.push([...lead(0, -1, gr.glen).reverse(), ...axis.slice(0, ra + 1)]);
    burns.push([...axis.slice(rb), ...lead(N - 1, 1, gr.down)]);
  }

  // ---- 2. the ground, fitted to the burns: first on a coarse grid ------------------------------
  const cc = M.coarse;
  const m = Math.round(S / cc) + 1;
  const coarse = new Float32Array(m * m);
  const burnDist = new Float32Array(m * m);
  const G = M.ground;
  for (let r = 0; r < m; r++) {
    for (let c = 0; c < m; c++) {
      const x = -half + c * cc;
      const z = -half + r * cc;
      // The burns near here: how far the nearest is, and their beds' heights blended (the
      // nearer a burn the more it counts, very strongly, so beside a burn the ground is its bed).
      let d = Infinity;
      let floor = 0;
      let weight = 0;
      let wide = 0;
      for (const b of burnPts) {
        const q = (b.x - x) * (b.x - x) + (b.z - z) * (b.z - z);
        if (q < d) {
          d = q;
          wide = b.wide ?? (b.main ? G.floorMain : G.floorSide);
        }
        const w = 1 / (q * q + 1e4);
        floor += b.bed * w;
        weight += w;
      }
      d = Math.sqrt(d);
      burnDist[r * m + c] = d;
      floor /= weight;
      // The valley side: nothing across the flat floor, then steeply up, easing onto the tops.
      const out = Math.max(0, d - wide);
      const top = G.hill[0] + (G.hill[1] - G.hill[0]) * noise(seed, 1, x, z, 1300);
      const reach = G.reach[0] + (G.reach[1] - G.reach[0]) * noise(seed, 2, x, z, 900);
      const side = top * (1 - Math.exp(-Math.pow(out / reach, 1.25)));
      // Hillocks and hollows on the hill, none by the water.
      const lumps = (noise(seed, 3, x, z, 520) - 0.5) * 2 + (noise(seed, 4, x, z, 260) - 0.5) * 1 + (noise(seed, 5, x, z, 120) - 0.5) * 0.4;
      // (The long route: the glen's walls, steeper than a truck can cross or climb, before the hill.)
      const wall = LONG ? mix(LG.wall.height, noise(seed, 40, x, z, 600)) * sstep(out / LG.wall.run) : 0;
      coarse[r * m + c] = floor + side + wall + lumps * G.lumps * Math.min(1, out / G.lumpsFrom);
    }
  }
  // Worked from "the nearest burn", the tops come out as knife edges where two burns' sides
  // meet. Away from the water the land is rounded off: each coarse point eased toward the
  // mean of the ground `G.round` m round it, the more the further it is from a burn.
  {
    const k = Math.max(1, Math.round(G.round / cc));
    for (let pass = 0; pass < 2; pass++) {
      const was = Float32Array.from(coarse);
      for (let r = 0; r < m; r++) {
        for (let c = 0; c < m; c++) {
          let sum = 0;
          let count = 0;
          for (let j = Math.max(0, r - k); j <= Math.min(m - 1, r + k); j++) {
            for (let i = Math.max(0, c - k); i <= Math.min(m - 1, c + k); i++) {
              sum += was[j * m + i];
              count++;
            }
          }
          const far = Math.min(1, Math.max(0, (burnDist[r * m + c] - G.roundFrom) / G.roundFrom));
          coarse[r * m + c] = was[r * m + c] * (1 - far) + (sum / count) * far;
        }
      }
    }
  }
  // ---- 2b. LANDFORMS: the big features that make one estate unlike another -----------------------
  // A made estate owes nothing to a real place, so on top of the valleys it is given a few
  // strong shapes, each at a spot on the hills clear of the others (CONFIG.made.landforms):
  //   peak     a mountain, ridged, far higher than the hills round it;
  //   mesa     a flat-topped block with cliffs all round;
  //   crater   a ring of high ground round a hollow, with a tarn of soft ground in its floor;
  //   terraces a hillside cut into broad steps with steep risers between;
  //   gorge    the main burn's valley shut in between walls for a stretch (the valley track runs through it).
  // They are made after the rounding above, so their edges stay sharp.
  const LF = M.landforms;
  const landforms: Made['landforms'] = [];
  const tarns: { x: number; z: number; r: number }[] = [];
  {
    const cAtXZ = (x: number, z: number): number => coarse[Math.min(m - 1, Math.max(0, Math.round((z + half) / cc))) * m + Math.min(m - 1, Math.max(0, Math.round((x + half) / cc)))];
    // (Which, by the country: W4. A quarry's benches and flooded pits; a moor's broad tops.)
    const kinds = [...LF.kinds];
    // (Shuffled by the seed; a gorge always, the others as many as `count` says.)
    for (let i = kinds.length - 1; i > 0; i--) {
      const j = Math.floor(rnd() * (i + 1));
      [kinds[i], kinds[j]] = [kinds[j], kinds[i]];
    }
    const count = Math.round(between(LF.count[0], LF.count[1]));
    for (let k = 0; k < count; k++) {
      // A spot up on the hills, well inside the estate and clear of the other landforms.
      let spot: P2 | null = null;
      for (let tries = 0; tries < 60 && !spot; tries++) {
        const x = between(-half + LF.edge, half - LF.edge);
        const z = between(-half + LF.edge, half - LF.edge);
        const d = burnDist[Math.round((z + half) / cc) * m + Math.round((x + half) / cc)];
        if (d > LF.fromBurn && landforms.every((f) => Math.hypot(f.x - x, f.z - z) > LF.apart)) spot = [x, z];
      }
      if (!spot) continue;
      const [fx, fz] = spot;
      const kind = kinds[k % kinds.length];
      const base = cAtXZ(fx, fz);
      const R = kind === 'peak' ? between(LF.peak.radius[0], LF.peak.radius[1]) : kind === 'mesa' ? between(LF.mesa.radius[0], LF.mesa.radius[1]) : kind === 'crater' ? between(LF.crater.radius[0], LF.crater.radius[1]) : between(LF.terraces.radius[0], LF.terraces.radius[1]);
      const A = kind === 'peak' ? between(LF.peak.height[0], LF.peak.height[1]) : kind === 'mesa' ? between(LF.mesa.height[0], LF.mesa.height[1]) : kind === 'crater' ? between(LF.crater.rim[0], LF.crater.rim[1]) : 0;
      landforms.push({ kind, x: fx, z: fz, r: R });
      if (kind === 'crater') tarns.push({ x: fx, z: fz, r: R * 0.32 });
      const smoothstep = (a: number, b: number, v: number): number => {
        const t = Math.min(1, Math.max(0, (v - a) / (b - a)));
        return t * t * (3 - 2 * t);
      };
      for (let r = 0; r < m; r++) {
        for (let c = 0; c < m; c++) {
          const x = -half + c * cc;
          const z = -half + r * cc;
          const d = Math.hypot(x - fx, z - fz);
          if (d > R * 1.6) continue;
          const i = r * m + c;
          // (Nothing is built over a burn: they keep their valleys.)
          const dry = smoothstep(40, 160, burnDist[i]);
          if (kind === 'peak') {
            if (d < R) coarse[i] += A * Math.pow(1 - d / R, 1.5) * (0.75 + 0.5 * noise(seed, 20 + k, x, z, 170)) * dry;
          } else if (kind === 'mesa') {
            // Up to a level top inside, by a cliff `LF.mesa.cliff` m wide at the edge (the edge itself wanders a little).
            const edge = R * (0.85 + 0.3 * noise(seed, 30 + k, x, z, 260));
            const on = smoothstep(edge, edge - LF.mesa.cliff, d) * dry;
            coarse[i] = Math.max(coarse[i], coarse[i] * (1 - on) + (base + A + (noise(seed, 31 + k, x, z, 90) - 0.5) * 6) * on);
          } else if (kind === 'crater') {
            const ring = Math.exp(-Math.pow((d - R * 0.62) / (R * 0.22), 2));
            const bowl = d < R * 0.5 ? 1 - Math.pow(d / (R * 0.5), 2) : 0;
            coarse[i] += (A * ring - LF.crater.depth * bowl) * dry;
          } else {
            // Terraces: the height drawn toward flat steps with short steep risers, fading out at the edge.
            const step = LF.terraces.step;
            const f = coarse[i] / step;
            const stepped = (Math.floor(f) + smoothstep(0.72, 1, f - Math.floor(f))) * step;
            const w = smoothstep(R, R * 0.6, d) * dry;
            coarse[i] = coarse[i] * (1 - w) + stepped * w;
          }
        }
      }
    }
    // The gorge: for a stretch of the main burn the valley's sides are raised into walls close in
    // on the water, leaving a floor just wide enough for the burn and a track.
    const gx = between(-0.25, 0.05) * S;
    const gl = between(LF.gorge.length[0], LF.gorge.length[1]);
    const wall = between(LF.gorge.wall[0], LF.gorge.wall[1]);
    if (!LONG) landforms.push({ kind: 'gorge', x: gx + gl / 2, z: mainZ(gx + gl / 2), r: gl / 2 });
    for (let r = 0; r < m && !LONG; r++) {
      for (let c = 0; c < m; c++) {
        const x = -half + c * cc;
        const z = -half + r * cc;
        const along = Math.min(1, Math.max(0, Math.min(x - gx, gx + gl - x) / 120 + 0.0));
        if (along <= 0) continue;
        const d = Math.abs(z - mainZ(x));
        if (d > LF.gorge.outer) continue;
        const up = Math.min(1, Math.max(0, (d - LF.gorge.floor) / LF.gorge.rise));
        const out = Math.min(1, Math.max(0, (LF.gorge.outer - d) / (LF.gorge.outer * 0.4)));
        coarse[r * m + c] += wall * up * up * (3 - 2 * up) * out * along;
      }
    }
  }

  // Then every point of the game's grid, smoothly between the coarse ones (a cubic curve
  // through four of them each way), with a little fine roughness.
  const H = new Float32Array(n * n);
  {
    const ratio = cc / cell;
    const weights = (t: number): [number, number, number, number] => [(-t * t * t + 2 * t * t - t) / 2, (3 * t * t * t - 5 * t * t + 2) / 2, (-3 * t * t * t + 4 * t * t + t) / 2, (t * t * t - t * t) / 2];
    const clampI = (i: number): number => Math.min(m - 1, Math.max(0, i));
    const rows = new Float32Array(m * n);
    // (The long route: the curve is held between the two coarse points it runs between. Where a
    // flat floor meets a steep wall a free curve dips below the floor first: a moat at the wall's foot.)
    const hold = (v: number, a: number, b: number): number => (LONG ? Math.min(Math.max(a, b), Math.max(Math.min(a, b), v)) : v);
    for (let c = 0; c < n; c++) {
      const f = c / ratio;
      const i = Math.min(m - 2, Math.floor(f));
      const w = weights(f - i);
      for (let r = 0; r < m; r++) rows[r * n + c] = hold(coarse[r * m + clampI(i - 1)] * w[0] + coarse[r * m + i] * w[1] + coarse[r * m + clampI(i + 1)] * w[2] + coarse[r * m + clampI(i + 2)] * w[3], coarse[r * m + i], coarse[r * m + clampI(i + 1)]);
    }
    for (let r = 0; r < n; r++) {
      const f = r / ratio;
      const i = Math.min(m - 2, Math.floor(f));
      const w = weights(f - i);
      const z = -half + r * cell;
      for (let c = 0; c < n; c++) {
        const x = -half + c * cell;
        const rough = (noise(seed, 6, x, z, 34) - 0.5) * G.rough[0] + (noise(seed, 7, x, z, 11) - 0.5) * G.rough[1];
        H[r * n + c] = hold(rows[clampI(i - 1) * n + c] * w[0] + rows[i * n + c] * w[1] + rows[clampI(i + 1) * n + c] * w[2] + rows[clampI(i + 2) * n + c] * w[3], rows[i * n + c], rows[clampI(i + 1) * n + c]) + rough;
      }
    }
  }
  const heightAt = (x: number, z: number): number => {
    const fc = Math.min(n - 1.001, Math.max(0, (x + half) / cell));
    const fr = Math.min(n - 1.001, Math.max(0, (z + half) / cell));
    const c = Math.floor(fc);
    const r = Math.floor(fr);
    const u = fc - c;
    const v = fr - r;
    return (H[r * n + c] * (1 - u) + H[r * n + c + 1] * u) * (1 - v) + (H[(r + 1) * n + c] * (1 - u) + H[(r + 1) * n + c + 1] * u) * v;
  };

  /** For every grid point within `reach` m of a line (points a metre apart): its distance from the line and the index of the line's nearest point. */
  const nearD = new Float32Array(n * n);
  const nearK = new Int32Array(n * n);
  const nearLine = (line: P2[], reach: number, each: (i: number, dist: number, along: number) => void, every = 2): void => {
    nearD.fill(Infinity);
    const touched: number[] = [];
    const span = Math.ceil(reach / cell);
    const reach2 = reach * reach;
    for (let k = 0; k < line.length; k += every) {
      const px = line[k][0];
      const pz = line[k][1];
      const c0 = Math.round((px + half) / cell);
      const r0 = Math.round((pz + half) / cell);
      for (let r = Math.max(0, r0 - span); r <= Math.min(n - 1, r0 + span); r++) {
        const dz = -half + r * cell - pz;
        for (let c = Math.max(0, c0 - span); c <= Math.min(n - 1, c0 + span); c++) {
          const dx = -half + c * cell - px;
          const q = dx * dx + dz * dz;
          if (q > reach2) continue;
          const i = r * n + c;
          if (nearD[i] === Infinity) touched.push(i);
          if (q < nearD[i]) {
            nearD[i] = q;
            nearK[i] = k;
          }
        }
      }
    }
    for (const i of touched) each(i, Math.sqrt(nearD[i]), nearK[i]);
  };

  // The burns' own beds: a shallow channel cut along each, and how far every point is from water.
  const water = new Float32Array(n * n).fill(1e6);
  // (Which burn is nearest each point: the river, 0, or a side burn. For the fords' depth: W2.)
  const waterK = new Int16Array(n * n);
  burns.forEach((line, k) => {
    const pts = resample(line, 1).filter(([x, z]) => Math.abs(x) < half + 20 && Math.abs(z) < half + 20);
    const width = LONG || k === 0 ? G.bedMain[0] : G.bedSide[0];
    const depth = LONG || k === 0 ? G.bedMain[1] : G.bedSide[1];
    nearLine(pts, 30, (i, d) => {
      if (d < water[i]) {
        water[i] = d;
        waterK[i] = k;
      }
      if (d < width) H[i] -= depth * (1 - (d / width) * (d / width));
    });
  });

  // ---- 3. the tracks ------------------------------------------------------------------------------
  const T = M.track;
  const cAt = (c: number, r: number): number => coarse[Math.min(m - 1, Math.max(0, r)) * m + Math.min(m - 1, Math.max(0, c))];
  const cSlope = (c: number, r: number): number => Math.hypot(cAt(c + 1, r) - cAt(c - 1, r), cAt(c, r + 1) - cAt(c, r - 1)) / (2 * cc);
  const MOVES: P2[] = [[1, 0], [-1, 0], [0, 1], [0, -1], [1, 1], [1, -1], [-1, 1], [-1, -1], [2, 1], [2, -1], [-2, 1], [-2, -1], [1, 2], [1, -2], [-1, 2], [-1, -2]];
  /**
   * The cheapest way over the coarse grid from one of its points to another. What a step
   * costs: its length; more for a gradient along it past 70 % of `maxGrade` (steeply more
   * beyond it), for a side slope, and for crossing a burn. And a track cannot turn sharply:
   * each step may bend at most `maxTurnDeg` from the last (a truck has to get round it), so a
   * climb too steep to take straight is made in wide loops, as a forest road is.
   */
  const ND = MOVES.length;
  const moveLen = MOVES.map(([dc, dr]) => Math.hypot(dc, dr));
  const turnCos = MOVES.map((a, i) => MOVES.map((b, j) => (a[0] * b[0] + a[1] * b[1]) / (moveLen[i] * moveLen[j])));
  /** The rules a way is found by: a built track's (`CONFIG.made.track`), or a side trail's, which may climb and bend more (`CONFIG.made.trails`). */
  type Rules = { maxGrade: number; gradeCost: number; maxTurnDeg: number; turnCost: number; sideCost: number; fordCost: number; fordClear: number; reuseCost: number };
  const cheapest = (from: number, to: number, startDir = -1, avoid: Set<number> | null = null, rules: Rules = T, extra: ((j: number) => number) | null = null): number[] => {
    const minCos = Math.cos((rules.maxTurnDeg * Math.PI) / 180);
    // (A state is a grid point and the direction it was arrived by.)
    const cost = new Float64Array(m * m * ND).fill(Infinity);
    const prev = new Int32Array(m * m * ND).fill(-1);
    const done = new Uint8Array(m * m * ND);
    const heap: number[] = [];
    const push = (i: number): void => {
      heap.push(i);
      let k = heap.length - 1;
      while (k > 0) {
        const p = (k - 1) >> 1;
        if (cost[heap[p]] <= cost[heap[k]]) break;
        [heap[p], heap[k]] = [heap[k], heap[p]];
        k = p;
      }
    };
    const pop = (): number => {
      const top = heap[0];
      const last = heap.pop()!;
      if (heap.length) {
        heap[0] = last;
        let k = 0;
        for (;;) {
          const l = 2 * k + 1;
          const r = l + 1;
          let s = k;
          if (l < heap.length && cost[heap[l]] < cost[heap[s]]) s = l;
          if (r < heap.length && cost[heap[r]] < cost[heap[s]]) s = r;
          if (s === k) break;
          [heap[s], heap[k]] = [heap[k], heap[s]];
          k = s;
        }
      }
      return top;
    };
    const step = (i: number, d: number, was: number, soFar: number, state: number): void => {
      const c = (i % m) + MOVES[d][0];
      const r = Math.floor(i / m) + MOVES[d][1];
      if (c < 1 || r < 1 || c > m - 2 || r > m - 2) return;
      if (was >= 0 && turnCos[was][d] < minCos) return;
      const j = r * m + c;
      const s2 = j * ND + d;
      if (done[s2]) return;
      const run = moveLen[d] * cc;
      const over = Math.max(0, Math.abs(coarse[j] - coarse[i]) / run / rules.maxGrade - 0.7);
      const bend = was >= 0 ? (1 - turnCos[was][d]) * rules.turnCost : 0;
      // (`avoid`: ground another track already uses is very dear, so a track never doubles back over one.)
      const total = soFar + run * (1 + over * over * rules.gradeCost + cSlope(c, r) * rules.sideCost + bend + (extra ? extra(j) : 0)) + (burnDist[j] < rules.fordClear ? rules.fordCost : 0) + (avoid?.has(j) ? rules.reuseCost : 0);
      if (total < cost[s2]) {
        cost[s2] = total;
        prev[s2] = state;
        push(s2);
      }
    };
    // (`startDir`: the way the track arrives here, when it carries on from another: its first step may bend no more than any other.)
    for (let d = 0; d < ND; d++) step(from, d, startDir, 0, -1);
    let end = -1;
    while (heap.length) {
      const s1 = pop();
      if (done[s1]) continue;
      done[s1] = 1;
      const i = Math.floor(s1 / ND);
      if (i === to) {
        end = s1;
        break;
      }
      for (let d = 0; d < ND; d++) step(i, d, s1 % ND, cost[s1], s1);
    }
    const path: number[] = [];
    for (let s1 = end; s1 >= 0; s1 = prev[s1]) path.push(Math.floor(s1 / ND));
    path.push(from);
    return path.reverse();
  };
  const cPoint = (i: number): P2 => [-half + (i % m) * cc, -half + Math.floor(i / m) * cc];
  /** A coarse path as a smooth line of points a metre apart. */
  const asLine = (path: number[]): P2[] => resample(rounded(rounded(resample(path.map(cPoint), 1), T.round), T.round), 1);
  const lengthOf = (line: P2[]): number => line.length - 1;

  let gateAt = 0;
  let mainWay: P2[] = [];
  let ways: P2[][] = [];
  if (LONG) {
    // THE LONG ROUTE's tracks are not searched for: the main track is the axis moved onto its
    // bank, each gate's other ways through are tracks of their own, and so is each branch.
    const N = axis.length;
    const line = (a: number, b: number, off: (k: number) => number): P2[] => {
      const pts: P2[] = [];
      for (let k = Math.max(0, a); k <= Math.min(N - 1, b); k++) pts.push(axisAt(k, off(k)));
      return resample(pts, 1);
    };
    for (const gt of lgates) for (const l of gt.lanes) l.pts = line(gt.a, gt.b, l.off);
    mainWay = line(0, N - 1, mainOff);
    // (The main track last: where a lane or a branch meets it, its bench is the one that stands.)
    ways = [...lbranches.map((b) => b.pts), ...lgates.flatMap((gt) => gt.lanes.slice(1).map((l) => l.pts)), mainWay];
    gateAt = mainWay.length - 1 - LG.endGate;
  } else {
  // The yard: level ground on the valley floor, a little way off the main burn, toward the low end.
  let yard = -1;
  {
    const yx = between(0.12, 0.28) * S;
    let best = Infinity;
    for (let r = 2; r < m - 2; r++) {
      for (let c = 2; c < m - 2; c++) {
        const [x, z] = cPoint(r * m + c);
        const d = burnDist[r * m + c];
        // (On the valley's flat floor, clear of the burn: not up its side, where a pad would have to be dug out of the hill.)
        if (Math.abs(x - yx) > 260 || d < 35 || d > G.floorMain + 45 || Math.abs(z) > half - 200) continue;
        const score = cSlope(c, r) + Math.abs(x - yx) / 4000 + Math.max(0, d - G.floorMain) / 400;
        if (score < best) [best, yard] = [score, r * m + c];
      }
    }
    if (yard < 0) yard = Math.floor(m / 2) * m + Math.floor(m * 0.7);
  }
  // The far gate: up on the hill, a climb above the yard and far enough off that the track to it is a drive.
  const [yx, yz] = cPoint(yard);
  // (If nowhere fits, the search is widened step by step: further off, a smaller climb, steeper ground.)
  const candidates: number[] = [];
  for (let wider = 0; wider < 4 && !candidates.length; wider++) {
    const far = T.gate.distance[1] * (1 + 0.3 * wider);
    const least = T.gate.climb[0] * (1 - 0.25 * wider);
    for (let r = 3; r < m - 3; r++) {
      for (let c = 3; c < m - 3; c++) {
        const i = r * m + c;
        const [x, z] = cPoint(i);
        const d = Math.hypot(x - yx, z - yz);
        const up = coarse[i] - coarse[yard];
        if (d > T.gate.distance[0] && d < far && up > least && up < T.gate.climb[1] && cSlope(c, r) < 0.3 + 0.08 * wider && burnDist[i] > 110 && Math.abs(x) < half - 260 && Math.abs(z) < half - 260) candidates.push(i);
      }
    }
  }
  let hill: P2[] = [];
  let hillNodes: number[] = [];
  let gateNode = yard;
  // (Of a few tried, the one whose track comes nearest the length wanted.)
  let miss = Infinity;
  for (let tries = 0; tries < 12 && candidates.length && miss > 0; tries++) {
    const pick = candidates[Math.floor(rnd() * candidates.length)];
    const nodes = cheapest(yard, pick);
    const line = asLine(nodes);
    const len = lengthOf(line);
    const off = Math.max(0, T.gate.length[0] - len, len - T.gate.length[1]);
    if (off < miss) {
      miss = off;
      hill = line;
      hillNodes = nodes;
      gateNode = pick;
      gateAt = len;
    }
  }
  if (!hill.length) {
    // (No hill within reach of the yard: a short track along the valley floor instead.)
    const along = Math.min(m - 3, (yard % m) + 30) + Math.floor(yard / m) * m;
    hillNodes = cheapest(yard, along);
    hill = asLine(hillNodes);
    gateNode = along;
    gateAt = lengthOf(hill);
  }
  // On from the gate to the highest ground within reach of it.
  let top = gateNode;
  {
    const [gx, gz] = cPoint(gateNode);
    // (Well inside the estate's edge: the second truck is left near there, and the map's ring round her has to fit.)
    for (let r = 9; r < m - 9; r++) {
      for (let c = 9; c < m - 9; c++) {
        const i = r * m + c;
        const [x, z] = cPoint(i);
        if (Math.hypot(x - gx, z - gz) < T.topReach && coarse[i] > coarse[top] && cSlope(c, r) < 0.3) top = i;
      }
    }
  }
  // (It carries on the way it arrived, and keeps off the ground the hill track has used.)
  let arrive = -1;
  if (hillNodes.length > 1) {
    const a = hillNodes[hillNodes.length - 2];
    const b = hillNodes[hillNodes.length - 1];
    arrive = MOVES.findIndex(([dc, dr]) => dc === (b % m) - (a % m) && dr === Math.floor(b / m) - Math.floor(a / m));
  }
  const used = new Set<number>();
  for (const i of hillNodes.slice(0, -1)) for (let dr = -2; dr <= 2; dr++) for (let dc = -2; dc <= 2; dc++) used.add(i + dr * m + dc);
  const beyondNodes = top !== gateNode ? cheapest(gateNode, top, arrive, used) : [];
  const beyond = beyondNodes.length > 2 ? asLine(beyondNodes) : [];
  // (The hill track starts a little behind the yard, so the truck stands on it facing up it.)
  mainWay = [...hill, ...beyond.slice(1)];
  // The valley track: from the estate's west edge to its east edge, by way of the yard.
  const edgeNode = (c: number): number => {
    let best = -1;
    let score = Infinity;
    for (let r = 3; r < m - 3; r++) {
      const i = r * m + c;
      const s = Math.abs(burnDist[i] - 70) + cSlope(c, r) * 600;
      if (s < score) [score, best] = [s, i];
    }
    return best;
  };
  const westNodes = cheapest(edgeNode(2), yard);
  ways = [asLine(westNodes), asLine(cheapest(yard, edgeNode(m - 3))), mainWay];
  // The way back: from the hill track's top down another side to the valley track, so the drive
  // is a round and not out-and-back. It keeps off the ground the way up used.
  if (beyondNodes.length > 2 && westNodes.length > 12) {
    const taken = new Set<number>(used);
    for (const i of beyondNodes.slice(0, -1)) for (let dr = -2; dr <= 2; dr++) for (let dc = -2; dc <= 2; dc++) taken.add(i + dr * m + dc);
    const join = westNodes[Math.floor(westNodes.length * between(0.25, 0.6))];
    const down = cheapest(top, join, -1, taken);
    // (Put first, so it is built first: where it meets another track, that one's bench is the one that stands.)
    if (down.length > 6) ways.unshift(asLine(down));
  }
  }
  /** Which of `ways` is the hill track. */
  const MAIN = ways.indexOf(mainWay);
  const route = mainWay.slice(0, gateAt + 1);

  // Where the slice's soft stretch and bog lie along the hill track (as fractions of its length to the gate).
  const L = M.layout;
  const softFrom = gateAt * L.soft[0];
  const softTo = gateAt * L.soft[1];
  const bogFrom = gateAt * L.bog;
  const bogTo = bogFrom + L.bogLength;

  // ---- 4. softness, and the tracks graded in ----------------------------------------------------
  // From the lie of the land (as for the surveyed place): firm on a draining slope, softer on
  // the flat, and up to bog where the ground lies below the ground round it; wet in the burns.
  const Gs = M.softness;
  const boxMean = (a: Float32Array, r: number): Float32Array => {
    const w = n + 1;
    const sum = new Float64Array(w * w);
    for (let j = 0; j < n; j++) {
      let row = 0;
      for (let i = 0; i < n; i++) {
        row += a[j * n + i];
        sum[(j + 1) * w + i + 1] = sum[j * w + i + 1] + row;
      }
    }
    const out = new Float32Array(n * n);
    for (let j = 0; j < n; j++) {
      const j0 = Math.max(0, j - r);
      const j1 = Math.min(n - 1, j + r);
      for (let i = 0; i < n; i++) {
        const i0 = Math.max(0, i - r);
        const i1 = Math.min(n - 1, i + r);
        out[j * n + i] = (sum[(j1 + 1) * w + i1 + 1] - sum[j0 * w + i1 + 1] - sum[(j1 + 1) * w + i0] + sum[j0 * w + i0]) / ((j1 - j0 + 1) * (i1 - i0 + 1));
      }
    }
    return out;
  };
  const round = boxMean(H, Math.round(Gs.dipAcross / 2 / cell));
  const smooth = boxMean(H, 2);
  const soft = new Float32Array(n * n);
  for (let r = 0; r < n; r++) {
    for (let c = 0; c < n; c++) {
      const i = r * n + c;
      const dx = (smooth[r * n + Math.min(n - 1, c + 1)] - smooth[r * n + Math.max(0, c - 1)]) / (2 * cell);
      const dz = (smooth[Math.min(n - 1, r + 1) * n + c] - smooth[Math.max(0, r - 1) * n + c]) / (2 * cell);
      const flat = Math.min(1, Math.max(0, 1 - Math.hypot(dx, dz) / Gs.flatSlope));
      const dip = Math.min(1, Math.max(0, (round[i] - H[i]) / Gs.dipDepth));
      const x = -half + c * cell;
      const z = -half + r * cell;
      let s = Gs.firm + (noise(seed, 8, x, z, 15) - 0.5) * 2 * Gs.patch + Gs.flat * flat + Gs.dip * dip * (0.35 + 0.65 * flat);
      // The burn's bed and its banks.
      if (water[i] < Gs.burnBank) s = Math.max(s, Gs.burn * (1 - water[i] / Gs.burnBank) + s * (water[i] / Gs.burnBank));
      soft[i] = Math.min(0.95, Math.max(0.15, s));
    }
  }
  // A crater's floor holds a tarn: bog, deepest in the middle.
  for (const t of tarns) {
    const span = Math.ceil(t.r / cell);
    const c0 = Math.round((t.x + half) / cell);
    const r0 = Math.round((t.z + half) / cell);
    for (let r = Math.max(0, r0 - span); r <= Math.min(n - 1, r0 + span); r++) {
      for (let c = Math.max(0, c0 - span); c <= Math.min(n - 1, c0 + span); c++) {
        const d = Math.hypot(-half + c * cell - t.x, -half + r * cell - t.z);
        if (d < t.r) soft[r * n + c] = Math.max(soft[r * n + c], 0.5 + 0.42 * (1 - d / t.r));
      }
    }
  }
  const surface = new Uint8Array(n * n);
  const wayDist = new Float32Array(n * n).fill(1e6);
  const ramp = (s: number, a: number, b: number, edge: number): number => Math.min(1, Math.max(0, Math.min(s - a, b - s) / edge + 1));
  const profiles: Float32Array[] = [];
  // BRIDGES (W3; CONFIG.made.bridges): which river crossings are bridged, and each bridge's
  // weight limit, by a fixed rule from where the crossing is (a hash, not the random stream).
  const BR = M.bridges;
  const hashAt = (x: number, z: number, salt: number): number => {
    let h = (Math.round(x) * 73856093) ^ (Math.round(z) * 19349663) ^ (seed * 83492791) ^ salt;
    h = Math.imul(h ^ (h >>> 16), 0x45d9f3b);
    h = Math.imul(h ^ (h >>> 16), 0x45d9f3b);
    return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
  };
  const bridgeHere = (x: number, z: number): boolean => hashAt(x, z, 1) < BR.share;
  const bridgeSpans: { way: number; a: number; b: number }[] = [];
  ways.forEach((line, w) => {
    // The track's own heights: the ground's along it, smoothed along its length.
    const raw = line.map(([x, z]) => heightAt(x, z));
    const profile = new Float32Array(line.length);
    for (let i = 0; i < line.length; i++) {
      let sum = 0;
      for (let j = i - T.smooth; j <= i + T.smooth; j++) sum += raw[Math.min(line.length - 1, Math.max(0, j))];
      profile[i] = sum / (2 * T.smooth + 1);
    }
    // (The hill track is level through the yard, so the yard's pad and the track leaving it meet.)
    if (w === MAIN) {
      const flatTo = Math.min(profile.length - 1, L.yard + L.yardRadius + 9);
      for (let i = 0; i <= flatTo; i++) profile[i] = profile[L.yard];
    }
    // Cut and fill: nowhere may the track itself be steeper than `buildGrade`. Where the ground
    // is, the track is held to that gradient (there and back along it), which leaves it in a
    // cutting or on a bank; then the corners that leaves are eased.
    for (let i = 1; i < profile.length; i++) profile[i] = Math.min(profile[i - 1] + T.buildGrade, Math.max(profile[i - 1] - T.buildGrade, profile[i]));
    for (let i = profile.length - 2; i >= 0; i--) profile[i] = Math.min(profile[i + 1] + T.buildGrade, Math.max(profile[i + 1] - T.buildGrade, profile[i]));
    {
      const eased = Float32Array.from(profile);
      for (let i = 0; i < profile.length; i++) {
        let sum = 0;
        for (let j = i - 6; j <= i + 6; j++) sum += eased[Math.min(profile.length - 1, Math.max(0, j))];
        profile[i] = sum / 13;
      }
    }
    // FORDS (W2): where the track crosses a burn it goes down into the channel to a ford on
    // the bed, `water.ford` m under the burn's water (never deeper than the burn), and climbs
    // out again no steeper than `fordGrade`. Only ever lowered: the track is not raised.
    const spans: [number, number][] = [];
    {
      const WA = M.water;
      const at = (i: number): number => Math.min(n - 1, Math.max(0, Math.round((line[i][1] + half) / cell))) * n + Math.min(n - 1, Math.max(0, Math.round((line[i][0] + half) / cell)));
      const floor: number[] = [];
      // (W3) Each place it crosses a burn, as a run of its points. Where it crosses the RIVER,
      // by the crossing's position (a fixed rule, no random numbers: nothing else moves), it
      // may be a BRIDGE instead: the track kept level across on a deck between the two banks,
      // the channel left open under it (`bridges` below), its weight limit by the same rule.
      const runs: number[][] = [];
      for (let i = 0; i < line.length; i++) {
        if (water[at(i)] > 1.6) continue;
        const last = runs[runs.length - 1];
        if (last && last[last.length - 1] >= i - 3) last.push(i);
        else runs.push([i]);
      }
      for (const run of runs) {
        const mid = run[Math.floor(run.length / 2)];
        const c = at(mid);
        if (waterK[c] === 0 && bridgeHere(line[mid][0], line[mid][1])) {
          // The deck's ends: the first points either side clear of the channel (and a little more).
          let a = run[0];
          let b = run[run.length - 1];
          while (a > 0 && water[at(a)] < G.bedMain[0] + BR.bank) a--;
          while (b < line.length - 1 && water[at(b)] < G.bedMain[0] + BR.bank) b++;
          // (Its ends a few metres onto the built track each side: more than a cell of the height
          // grid, so the deck lands on ground the track has levelled, not on the open bank's edge.)
          a = Math.max(0, a - BR.land);
          b = Math.min(line.length - 1, b + BR.land);
          // (Not where the track runs along the river rather than across it, nor where another track's bridge already is: a ford there.)
          const [mx, mz] = line[mid];
          if (b - a > BR.span || bridgeSpans.some((o) => Math.hypot(ways[o.way][Math.round((o.a + o.b) / 2)][0] - mx, ways[o.way][Math.round((o.a + o.b) / 2)][1] - mz) < 25)) {
            for (const i of run) floor.push(i, raw[i] + WA.main - Math.min(WA.main, WA.ford));
            continue;
          }
          for (let i = a + 1; i < b; i++) profile[i] = profile[a] + ((profile[b] - profile[a]) * (i - a)) / (b - a);
          spans.push([a, b]);
          bridgeSpans.push({ way: w, a, b });
          continue;
        }
        for (const i of run) {
          const deep = LONG || waterK[at(i)] === 0 ? WA.main : WA.side;
          floor.push(i, raw[i] + deep - Math.min(deep, WA.ford));
        }
      }
      if (floor.length) {
        for (let i = 0; i < profile.length; i++) {
          let lim = Infinity;
          for (let f = 0; f < floor.length; f += 2) lim = Math.min(lim, floor[f + 1] + Math.abs(i - floor[f]) * WA.fordGrade);
          if (lim < profile[i]) profile[i] = lim;
        }
      }
    }
    // (The deeper the cutting or the higher the bank, the wider its sides are laid back.)
    const lay = (i: number): number => Math.min(T.shoulderMax, T.shoulder + T.batter * Math.abs(profile[i] - raw[i]));
    profiles.push(profile);
    // Its softness along its length: firm, but for the slice's soft stretch and bog on the hill track, and soft where it fords a burn.
    const own = (i: number): number => {
      let s: number = T.softness;
      if (w === MAIN && !LONG) {
        s = Math.max(s, L.softness * ramp(i, softFrom, softTo, 12));
        s = Math.max(s, 0.6 * ramp(i, bogFrom - 22, bogTo + 22, 8));
        s = Math.max(s, L.bogSoftness * ramp(i, bogFrom, bogTo, 5));
      }
      return s;
    };
    const halfW = T.width / 2;
    nearLine(line, halfW + T.shoulderMax + 6, (i, d, along) => {
      // (Under a bridge's deck the river's channel is left as it is: W3.)
      // (Only the ground that lies below the deck: a bank standing higher is cut down to it, or the wheels would meet a step.)
      if (H[i] < profile[along] - 0.3 && spans.some(([a, b]) => along > a && along < b)) return;
      // Level across its width, blended out over its shoulders.
      let blend = Math.min(1, Math.max(0, 1 - (d - halfW) / lay(along)));
      blend = blend * blend * (3 - 2 * blend);
      H[i] = H[i] * (1 - blend) + profile[along] * blend;
      wayDist[i] = Math.min(wayDist[i], d);
      const here = Math.max(own(along), water[i] < 5 ? Gs.ford : 0);
      const wide = halfW + (here > 0.3 ? T.softSpread : 0);
      const on = Math.min(1, Math.max(0, 1 - (d - wide) / 1.5));
      const verge = Math.min(1, Math.max(0, 1 - (d - wide - 1.5) / 3));
      soft[i] = (soft[i] * (1 - verge) + Gs.verge * verge) * (1 - on) + here * on;
      if (on > 0.5) surface[i] = here < 0.3 ? 1 : 3;
    }, 1);
  });

  // THE OLD FORD BY EACH BRIDGE (W3): as many a Highland bridge has, a way down to a gravel ford
  // beside it, for what is too heavy for the bridge (a tank, a laden lorry): it leaves the track
  // `ford.from` m before the bridge, swings `ford.out` m to one side (by the crossing's rule),
  // goes down to `water.ford` m under the river's water, and back up to the track after it. Cut
  // into the ground (and the channel's bed raised to the ford there), never built up. A trail
  // on the map; `fordCut` marks where the river's bed is not to be read from (the ford's gravel).
  const oldFords: { pts: P2[]; at: P2; yaw: number }[] = [];
  const fordCut = new Uint8Array(n * n);
  for (const sp of bridgeSpans) {
    const line = ways[sp.way];
    const F = BR.ford;
    const s0 = Math.max(0, sp.a - F.from);
    const s1 = Math.min(line.length - 1, sp.b + F.from);
    const [cx, cz] = line[Math.round((sp.a + sp.b) / 2)];
    const ux = line[s1][0] - line[s0][0];
    const uz = line[s1][1] - line[s0][1];
    const ul = Math.hypot(ux, uz) || 1;
    const side = hashAt(cx, cz, 3) < 0.5 ? -1 : 1;
    const Mid: P2 = [cx + (-uz / ul) * F.out * side, cz + (ux / ul) * F.out * side];
    // A smooth curve from the track before the bridge, out to the ford, and back to the track after it.
    const pts: P2[] = [];
    const steps = Math.ceil((ul + F.out * 2) / 1);
    for (let k = 0; k <= steps; k++) {
      const t = k / steps;
      const a = (1 - t) * (1 - t);
      const b = 2 * (1 - t) * t;
      const c = t * t;
      pts.push([a * line[s0][0] + b * Mid[0] + c * line[s1][0], a * line[s0][1] + b * Mid[1] + c * line[s1][1]]);
    }
    // Its heights: where it is lowest the ford, `water.ford` under the river's water there; the ground cut down to no steeper than `fordGrade` either side.
    const raw = pts.map(([x, z]) => heightAt(x, z));
    let lowK = 0;
    for (let k = 1; k < raw.length; k++) if (raw[k] < raw[lowK]) lowK = k;
    const fordTop = raw[lowK] + M.water.main - M.water.ford;
    const target = raw.map((h, k) => {
      const ramp = fordTop + Math.abs(k - lowK) * M.water.fordGrade;
      return water[Math.min(n - 1, Math.max(0, Math.round((pts[k][1] + half) / cell))) * n + Math.min(n - 1, Math.max(0, Math.round((pts[k][0] + half) / cell)))] < G.bedMain[0] ? ramp : Math.min(h, ramp);
    });
    nearLine(pts, F.width / 2 + 3, (i, d, along) => {
      let blend = Math.min(1, Math.max(0, 1 - (d - F.width / 2) / 3));
      blend = blend * blend * (3 - 2 * blend);
      const want = H[i] * (1 - blend) + target[along] * blend;
      // (Down to the ramp everywhere; up to it only in the channel, where the ford's gravel is laid.)
      H[i] = water[i] < G.bedMain[0] ? want : Math.min(H[i], want);
      if (d < F.width / 2 + 1) {
        soft[i] = Math.max(T.softness, Gs.ford * 0.8);
        surface[i] = 3;
      }
    }, 1);
    nearLine(pts, 25, (i) => (fordCut[i] = 1), 2);
    oldFords.push({ pts, at: pts[lowK], yaw: Math.atan2(-(pts[Math.min(pts.length - 1, lowK + 3)][0] - pts[Math.max(0, lowK - 3)][0]), -(pts[Math.min(pts.length - 1, lowK + 3)][1] - pts[Math.max(0, lowK - 3)][1])) });
  }

  // ---- 4b. THE EXPEDITION: what lies on the hill track beyond the far gate -----------------------
  // The drive to the far gate is kept plain (it is where the game is learnt). Beyond it, every
  // so often, the track has something on it, in turn (CONFIG.made.hazards):
  //   rockfall  boulders down on the track, first one side then the other, to be threaded;
  //   washout   the track's surface gone in holes, one side then the other, so she lurches and twists;
  //   ditches   water bars cut across the track, a row of them, to be taken slowly;
  //   mire      a soft stretch (deep drift, in snow), with trees to winch from.
  const HZ = M.hazards;
  const hazards: Made['hazards'] = [];
  const rocks: [number, number, number, number][] = [];
  const cellAt = (x: number, z: number): number => Math.min(n - 1, Math.max(0, Math.round((z + half) / cell))) * n + Math.min(n - 1, Math.max(0, Math.round((x + half) / cell)));
  const offLine = (line: P2[], at: number, side: number): P2 => {
    const i = Math.min(line.length - 2, Math.max(1, Math.round(at)));
    const dx = line[i + 1][0] - line[i - 1][0];
    const dz = line[i + 1][1] - line[i - 1][1];
    const l = Math.hypot(dx, dz) || 1;
    return [line[i][0] + (dz / l) * side, line[i][1] - (dx / l) * side];
  };
  const mires: number[] = [];
  {
    // (Which, in turn, by the country: W4.)
    const order = [...HZ.order];
    let turn = Math.floor(rnd() * order.length);
    // (The long route: all along it, but not at a gate, a branch's mouth or the far gate.)
    const busy = (at: number): boolean => {
      const [x, z] = mainWay[Math.round(at)];
      return at > gateAt - 120 || lgates.some((gt) => Math.hypot(axis[gt.at][0] - x, axis[gt.at][1] - z) < (gt.b - gt.a) / 2 + 60) || lbranches.some((b) => Math.hypot(b.pts[0][0] - x, b.pts[0][1] - z) < 70 || Math.hypot(b.pts[b.pts.length - 1][0] - x, b.pts[b.pts.length - 1][1] - z) < 70);
    };
    for (let at = (LONG ? 300 : gateAt) + between(HZ.every[0], HZ.every[1]); at < mainWay.length - 1 - HZ.clearOfEnd; at += between(HZ.every[0], HZ.every[1])) {
      if (LONG && busy(at)) continue;
      const kind = order[turn++ % order.length];
      hazards.push({ kind, at: Math.round(at) });
      if (kind === 'rockfall') {
        for (let k = 0; k < HZ.rockfall.count; k++) {
          const side = (k % 2 ? 1 : -1) * between(HZ.rockfall.off[0], HZ.rockfall.off[1]);
          const [x, z] = offLine(mainWay, at + k * HZ.rockfall.spacing, side);
          const r = between(HZ.rockfall.size[0], HZ.rockfall.size[1]);
          rocks.push([Math.round(x * 100) / 100, Math.round(z * 100) / 100, Math.round(r * 100) / 100, Math.round(r * between(0.7, 1.2) * 100) / 100]);
        }
      } else if (kind === 'washout') {
        for (let k = 0; k < HZ.washout.count; k++) {
          const [x, z] = offLine(mainWay, at + k * HZ.washout.spacing, (k % 2 ? 1 : -1) * HZ.washout.off);
          H[cellAt(x, z)] -= between(HZ.washout.depth[0], HZ.washout.depth[1]);
        }
      } else if (kind === 'ditches') {
        for (let k = 0; k < HZ.ditches.count; k++) {
          for (const side of [-2.5, 0, 2.5]) {
            const [x, z] = offLine(mainWay, at + k * HZ.ditches.spacing, side);
            H[cellAt(x, z)] -= HZ.ditches.depth;
          }
        }
      } else {
        mires.push(at);
        for (let k = 0; k <= HZ.mire.length; k += 1.25) {
          for (let side = -3.5; side <= 3.5; side += 1.25) {
            const [x, z] = offLine(mainWay, at + k, side);
            const i = cellAt(x, z);
            const edge = Math.min(1, Math.min(k, HZ.mire.length - k) / 6);
            soft[i] = Math.max(soft[i], HZ.mire.softness * edge);
            if (edge > 0.5) surface[i] = 3;
          }
        }
      }
    }
  }
  // THE LONG ROUTE'S GATES (CONFIG.made.long), stamped into the ground the tracks have been
  // graded into. `wantTrees`: where a tree to winch from is put on purpose (stage 5).
  const wantTrees: P2[] = [];
  const named: { x: number; z: number; name: string }[] = [];
  const fordsWanted: { pts: P2[]; at: P2; depth: number }[] = [];
  /** (The long route.) Every grid point within `reach` m of the axis from `a` to `b`: its index, where along the axis it is, and how far to the axis's left (m). */
  const zone = (a: number, b: number, reach: number, each: (i: number, k: number, t: number) => void): void => {
    const from = Math.max(1, Math.round(a));
    const seg = axis.slice(from, Math.min(axis.length - 1, Math.round(b)) + 1);
    nearLine(seg, reach, (i, _d, along) => {
      // (Beyond the stretch's ends, nothing.)
      if (along < 2 || along > seg.length - 3) return;
      const k = from + along;
      const dx = axis[k + 1][0] - axis[k - 1][0];
      const dz = axis[k + 1][1] - axis[k - 1][1];
      const l = Math.hypot(dx, dz) || 1;
      each(i, k, ((-half + (i % n) * cell - axis[k][0]) * dz - (-half + Math.floor(i / n) * cell - axis[k][1]) * dx) / l);
    }, 2);
  };
  if (LONG) {
    const GT = LG.gate;
    const bedHalf = G.bedMain[0];
    /**
     * A FORD made of a lane where it crosses the river: its gravel is laid `depth` m under the
     * water right across the channel (the existing ford is only a causeway's crest), so the
     * whole crossing is waded; off the lane the channel is as deep as it was. Laid at the end,
     * when the river's level is known (`fordsWanted`). Trees stand on both banks to winch from.
     */
    const ford = (gt: LGate, l: LLane, depth: number): void => {
      for (let k = gt.a + 1; k <= gt.b; k++) {
        if (l.off(k - 1) * l.off(k) > 0 || !hasRiver(k)) continue;
        fordsWanted.push({ pts: l.pts, at: axis[k], depth });
        for (const [dk, side] of [[-11, 1], [11, 1], [-11, -1], [11, -1]]) wantTrees.push(axisAt(k + dk, side * (bedHalf + 7)));
        l.depth = depth;
      }
    };
    for (const b of lbranches) {
      if (b.kind !== 'loop') continue;
      // THE LOOP'S STAIR: its steep middle made rock steps (the graded ramp drawn toward level treads and short risers), with boulders beside them.
      const O = LG.loop;
      const from = Math.round(b.pts.length * O.stair[0]);
      const to = Math.round(b.pts.length * O.stair[1]);
      const h0 = heightAt(...b.pts[from]);
      nearLine(b.pts.slice(from, to), 7, (i, d, along) => {
        const f = (heightAt(...b.pts[from + along]) - h0) / O.step;
        H[i] += (sstep((f - Math.floor(f) - 0.55) / 0.45) - (f - Math.floor(f))) * O.step * (1 - sstep((d - 3) / 3)) * Math.min(1, along / 8, (to - from - along) / 8);
        if (d < 3) surface[i] = 1;
      }, 1);
      for (let at = from, j = 0; at < to; at += 11, j++) {
        const r = mix(LG.rocks.rock, rnd());
        const [x, z] = offLine(b.pts, at, (j % 2 ? 1 : -1) * (GT.lane - 0.6 + r));
        rocks.push([Math.round(x * 100) / 100, Math.round(z * 100) / 100, Math.round(r * 100) / 100, Math.round(r * 90) / 100]);
      }
      named.push({ x: b.pts[Math.round((from + to) / 2)][0], z: b.pts[Math.round((from + to) / 2)][1], name: 'the stair' });
    }
    for (const b of lbranches) {
      if (b.kind !== 'hard') continue;
      // THE HARD BRANCH'S FORD: where it crosses the river, `depth` m of water over its gravel.
      const j = b.pts.findIndex(([x, z]) => water[cellAt(x, z)] < 1.6);
      if (j < 0) continue;
      fordsWanted.push({ pts: b.pts, at: b.pts[j], depth: LG.hard.depth });
      b.depth = LG.hard.depth;
      for (const [dj, off] of [[-15, 6], [-15, -6], [15, 6], [15, -6]]) wantTrees.push(offLine(b.pts, j + dj, off));
      named.push({ x: b.pts[j][0], z: b.pts[j][1], name: 'deep ford' });
    }
    for (const gt of lgates) {
      const hard = gt.hard;
      if (gt.kind === 'crossing') {
        for (const l of gt.lanes) ford(gt, l, l.depth ?? M.water.ford);
        continue;
      }
      if (gt.kind === 'gully') {
        // THE WASHOUT: a gully right across the floor on the track's side of the river, and on
        // up the glen's wall. Its sides are as steep as `steep` on the built line (straight
        // down and up), `easy` on the line round, and a bank nobody drives everywhere else.
        const U = LG.gully;
        const D = mix(U.depth, hard);
        zone(gt.a, gt.b, GT.wide + LG.wall.run, (i, k, t) => {
          if (hasRiver(k) && t * gt.bank < bedHalf + 2) return;
          const near = (l: LLane, own: number): number => own + (1 - own) * sstep((Math.abs(t - l.off(k)) - 4) / 5);
          const slope = Math.min(near(gt.lanes[0], U.steep), near(gt.lanes[1], U.easy));
          const depth = D * Math.min(1, Math.max(0, 1 - (Math.abs(k - gt.at) - U.floor) / (D / slope)));
          H[i] -= depth;
          if (depth > D * 0.85) {
            soft[i] = Math.max(soft[i], U.softness);
            surface[i] = 3;
          }
        });
        for (const l of gt.lanes) for (const dk of [-1, 1]) for (const side of [-1, 1]) wantTrees.push(axisAt(gt.at + dk * (U.floor + D / (l.kind === 'easy' ? U.easy : U.steep) + 6), l.off(gt.at) + side * 5));
        named.push({ x: axis[gt.at][0], z: axis[gt.at][1], name: 'washed out' });
        gt.lanes[0].depth = D;
        continue;
      }
      // A ROCK BAR across the glen, `barH` high, with a notch for each lane (and the river's own).
      const bogLen = mix(LG.bog.length, hard);
      const bogSoft = mix(LG.bog.softness, hard);
      const top = (k: number, more: number): number => Math.min(1, Math.max(0, (gt.len / 2 + more - Math.abs(k - gt.at)) / more));
      /** A lane that goes over the bar: its own height at `k`, `dt` m to the left of its middle (rock steps; or a ledge, falling toward the river). */
      const over = (l: LLane, k: number, dt: number): number => {
        if (l.kind === 'rocks') {
          const hH = gt.barH * LG.rocks.share;
          const f = (hH * top(k, hH / mix(LG.rocks.grade, hard))) / LG.rocks.step;
          return (Math.floor(f) + sstep((f - Math.floor(f) - 0.55) / 0.45)) * LG.rocks.step;
        }
        const hH = gt.barH * LG.ledge.share;
        const u = top(k, hH / 0.12);
        return hH * sstep(u) + mix(LG.ledge.cross, hard) * dt * Math.sign(l.off(k)) * sstep(u * 2);
      };
      zone(gt.a, gt.b, GT.wide + LG.wall.run, (i, k, t) => {
        // (Twice as high where it meets the glen's sides: the foot of a wall is gentle for a few metres up, and a bar no higher than that could be walked round along it.)
        const plug = gt.barH * top(k, 8) * (1 + 2 * sstep((Math.abs(t) - 30) / 40));
        let best = plug;
        // (The river's own notch is a slot no wider than its deep water: no shallow margin is left to drive along through the bar.)
        if (hasRiver(k)) best = Math.min(best, plug * sstep((Math.abs(t) - bedHalf / 2) / 4.5));
        for (const l of gt.lanes) {
          if (l.kind === 'rocks' || l.kind === 'ledge') continue;
          const d = Math.abs(t - l.off(k));
          best = Math.min(best, plug * sstep((d - GT.lane) / GT.barRun));
          if (l.kind === 'bog' && d < GT.lane + 1.5 && Math.abs(k - gt.at) < bogLen / 2) {
            const e = Math.min(1, (bogLen / 2 - Math.abs(k - gt.at)) / 3);
            soft[i] = Math.max(soft[i], bogSoft * e);
            best -= LG.bog.dip * e * (1 - (d / (GT.lane + 1.5)) ** 2);
            if (e > 0.5) surface[i] = 3;
          }
        }
        for (const l of gt.lanes) {
          if (l.kind !== 'rocks' && l.kind !== 'ledge') continue;
          const dt = t - l.off(k);
          const halfL = l.kind === 'ledge' ? LG.ledge.half : GT.lane;
          const own = over(l, k, Math.max(-halfL, Math.min(halfL, dt)));
          if (own <= 0 && plug <= 0) continue;
          const w = sstep((Math.abs(dt) - halfL) / GT.barRun);
          // (Below a ledge the ground falls to the river: nothing stands between her and the water.)
          best = own * (1 - w) + (l.kind === 'ledge' && dt * Math.sign(l.off(k)) < 0 && Math.abs(dt) < halfL + GT.barRun ? Math.min(best, 0) : best) * w;
          if (Math.abs(dt) < halfL && own > 0.05) {
            soft[i] = T.softness;
            surface[i] = 1;
          }
        }
        H[i] += best;
      });
      for (const l of gt.lanes) {
        const [x, z] = axisAt(gt.at, l.off(gt.at));
        if (l.kind === 'bog') {
          // Trees to winch from, on purpose: beyond each end on both sides, and along it on one side and the other in turn (the hardest: one side only).
          for (const dk of [-1, 1]) for (const side of [-1, 1]) wantTrees.push(axisAt(gt.at + dk * (bogLen / 2 + LG.bog.beyond), l.off(gt.at) + side * (GT.lane + 2.2)));
          for (let dk = -bogLen / 2 + LG.bog.every / 2, j = 0; dk < bogLen / 2; dk += LG.bog.every, j++) wantTrees.push(axisAt(gt.at + dk, l.off(gt.at) + (hard > 0.7 || j % 2 ? gt.bank : -gt.bank) * (GT.lane + 2.2)));
          named.push({ x, z, name: 'bog' });
          l.length = bogLen;
          l.depth = bogSoft;
        } else if (l.kind === 'ford') {
          ford(gt, l, M.water.ford + mix(LG.ford.extra, hard));
        } else if (l.kind === 'rocks') {
          // Boulders beside the steps, one side and the other, to be threaded.
          const run = (gt.barH * LG.rocks.share) / mix(LG.rocks.grade, hard);
          for (let dk = -gt.len / 2 - run, j = 0; dk <= gt.len / 2 + run; dk += 9, j++) {
            const r = mix(LG.rocks.rock, rnd());
            const [bx, bz] = axisAt(gt.at + dk, l.off(gt.at + dk) + (j % 2 ? 1 : -1) * (GT.lane - 0.5 + r));
            rocks.push([Math.round(bx * 100) / 100, Math.round(bz * 100) / 100, Math.round(r * 100) / 100, Math.round(r * 90) / 100]);
          }
          named.push({ x, z, name: 'rock steps' });
          l.length = run;
          l.depth = mix(LG.rocks.grade, hard);
        } else if (l.kind === 'ledge') {
          named.push({ x, z, name: 'ledge' });
          l.depth = mix(LG.ledge.cross, hard);
        }
      }
    }
  }
  // Boulders lying about the hill: on steep ground and high ground, clear of the tracks.
  for (let k = 0; k < HZ.boulders.tries; k++) {
    const x = between(-half + 30, half - 30);
    const z = between(-half + 30, half - 30);
    const i = cellAt(x, z);
    const steep = Math.hypot(H[Math.min(n * n - 1, i + 1)] - H[Math.max(0, i - 1)], H[Math.min(n * n - 1, i + n)] - H[Math.max(0, i - n)]) / (2 * cell);
    if (wayDist[i] < HZ.boulders.clear || water[i] < 8 || steep < HZ.boulders.steep) continue;
    const r = between(HZ.boulders.size[0], HZ.boulders.size[1]);
    rocks.push([Math.round(x * 10) / 10, Math.round(z * 10) / 10, Math.round(r * 100) / 100, Math.round(r * between(0.6, 1.3) * 100) / 100]);
  }

  const [px0, pz0] = mainWay[L.yard];
  // ---- 4c. WHAT PEOPLE BUILT, AND WHAT GROWS -----------------------------------------------------
  // A farm by the valley track, a hut at the far gate, a bothy part way up, a mast and its hut
  // at the top, and a few ruins: each on a small levelled pad beside a track. Then bushes
  // along the tracks and reeds along the burns.
  const BD = M.buildings;
  const buildings: Region['buildings'] = [];
  const built: { x: number; z: number; name: string }[] = [];
  const build = (kind: Region['buildings'][number]['kind'], line: P2[], at: number, side: number, name = ''): void => {
    if (line.length < 40) return;
    const i = Math.min(line.length - 2, Math.max(1, Math.round(at)));
    const [x, z] = offLine(line, i, side);
    if (Math.abs(x) > half - 40 || Math.abs(z) > half - 40 || water[cellAt(x, z)] < 9) return;
    if (buildings.some((b) => Math.hypot(b.x - x, b.z - z) < 14)) return;
    // Its front faces the track.
    const yaw = Math.atan2(-(line[i][0] - x), -(line[i][1] - z));
    // A level, firm pad under it, at the height the ground has there.
    const level = H[cellAt(x, z)];
    const r = BD.pad;
    for (let dz = -r - 5; dz <= r + 5; dz += cell) {
      for (let dx = -r - 5; dx <= r + 5; dx += cell) {
        const d = Math.hypot(dx, dz);
        if (d > r + 5) continue;
        const k = cellAt(x + dx, z + dz);
        if (wayDist[k] < T.width / 2 + 1) continue;
        let blend = Math.min(1, Math.max(0, 1 - (d - r) / 5));
        blend = blend * blend * (3 - 2 * blend);
        H[k] = H[k] * (1 - blend) + level * blend;
        soft[k] = Math.min(soft[k], 0.5 - 0.35 * blend);
      }
    }
    buildings.push({ kind, x: Math.round(x * 100) / 100, z: Math.round(z * 100) / 100, yaw: Math.round(yaw * 1000) / 1000 });
    if (name) built.push({ x, z, name });
  };
  if (LONG) {
    // (The long route: a hut at the far gate and a bothy now and then, on the side away from the river.)
    const away = (at: number): number => bankAt((at * (axis.length - 1)) / (mainWay.length - 1));
    build('hut', mainWay, gateAt - 10, 9 * away(gateAt));
    for (const f of [0.31, 0.5, 0.75]) build('bothy', mainWay, mainWay.length * f, 12 * away(mainWay.length * f), 'bothy');
    // (What is seen from the route of each branch, besides its track leading off: a roof up the dead end, a cairn at the loop's top.)
    for (const b of lbranches) {
      if (b.kind === 'hard') {
        // (The old depot beyond the deep ford: a barn's roof and a mast, seen from the route across the river.)
        build('barn', b.pts, b.pts.length - 28, 13, 'The old depot');
        build('mast', b.pts, b.pts.length - 12, -12);
      } else build(b.kind === 'loop' ? 'cairn' : 'bothy', b.pts, b.kind === 'loop' ? b.pts.length * LG.loop.stair[1] + 12 : b.pts.length - 30, 11, b.kind === 'loop' ? 'cairn' : 'bothy');
    }
  } else {
    const east = ways[MAIN - 1];
    const west = ways[MAIN - 2];
    const farmAt = east.length * between(0.35, 0.6);
    build('house', east, farmAt, 15, 'The farm');
    build('barn', east, farmAt + 22, 17);
    build('ruin', east, farmAt - 26, -16);
    build('hut', mainWay, gateAt - 10, 9);
    const beyondLen = mainWay.length - 1 - gateAt;
    if (beyondLen > 300) build('bothy', mainWay, gateAt + beyondLen * between(0.45, 0.65), -12, 'bothy');
    if (beyondLen > 150) {
      build('mast', mainWay, mainWay.length - 10, 11, 'mast');
      build('hut', mainWay, mainWay.length - 16, -10);
    }
    for (const f of [0.2, 0.5, 0.8]) build(rnd() < 0.5 ? 'ruin' : 'bothy', west, west.length * (f + between(-0.08, 0.08)), (rnd() < 0.5 ? 1 : -1) * between(14, 26), rnd() < 0.5 ? 'ruin' : '');
  }
  // THE OLD CAMP (W4; CONFIG.made.camp, the abandoned military base's country): a concrete
  // apron beside a track with its huts round it and a mast, long left. Found on a random
  // stream of its own, so nothing made before it moves: the first place tried that is
  // nearly level, dry, well clear of the yard and of the other buildings.
  if (M.camp.on) {
    const C = M.camp;
    const crnd = random((seed ^ 0x2c1a9f53) >>> 0);
    for (let tries = 0; tries < C.tries; tries++) {
      const line = ways[Math.floor(crnd() * ways.length)];
      if (!line || line.length < 200) continue;
      const at = Math.round(40 + crnd() * (line.length - 80));
      const side = crnd() < 0.5 ? -1 : 1;
      const [x, z] = offLine(line, at, side * (C.radius + T.width / 2 + 1));
      if (Math.abs(x) > half - C.radius - 40 || Math.abs(z) > half - C.radius - 40) continue;
      if (Math.hypot(x - px0, z - pz0) < C.fromYard || buildings.some((b) => Math.hypot(b.x - x, b.z - z) < C.radius + 30)) continue;
      // Level enough: the ground over the apron within `rise` m of its middle's height.
      const level = heightAt(x, z);
      let ok = true;
      for (let a = 0; a < 8 && ok; a++) for (const r of [C.radius * 0.5, C.radius]) {
        const h = heightAt(x + Math.cos((a * Math.PI) / 4) * r, z + Math.sin((a * Math.PI) / 4) * r);
        if (Math.abs(h - level) > C.rise) ok = false;
      }
      if (!ok || water[cellAt(x, z)] < C.radius + 12) continue;
      // The apron: levelled, concrete, firm.
      for (let dz = -C.radius - 6; dz <= C.radius + 6; dz += cell) {
        for (let dx = -C.radius - 6; dx <= C.radius + 6; dx += cell) {
          const d = Math.hypot(dx, dz);
          if (d > C.radius + 6) continue;
          const k = cellAt(x + dx, z + dz);
          let blend = Math.min(1, Math.max(0, 1 - (d - C.radius) / 6));
          blend = blend * blend * (3 - 2 * blend);
          H[k] = H[k] * (1 - blend) + level * blend;
          if (d < C.radius) {
            soft[k] = C.softness;
            surface[k] = 2;
          }
        }
      }
      // Its huts in a ring, fronts to the middle, and a mast at the back.
      const toward = Math.atan2(line[at][0] - x, line[at][1] - z);
      for (let h = 0; h < C.huts; h++) {
        const a = toward + Math.PI * 0.35 + ((Math.PI * 1.3) * h) / Math.max(1, C.huts - 1);
        const hx = x + Math.sin(a) * (C.radius - 6);
        const hz = z + Math.cos(a) * (C.radius - 6);
        buildings.push({ kind: 'hut', x: Math.round(hx * 100) / 100, z: Math.round(hz * 100) / 100, yaw: Math.round(Math.atan2(-(x - hx), -(z - hz)) * 1000) / 1000 });
      }
      buildings.push({ kind: 'mast', x: Math.round((x - Math.sin(toward) * (C.radius - 4)) * 100) / 100, z: Math.round((z - Math.cos(toward) * (C.radius - 4)) * 100) / 100, yaw: 0 });
      built.push({ x, z, name: 'The old camp' });
      break;
    }
  }
  const bushes: [number, number, number, number][] = [];
  {
    const U = M.bushes;
    const steepAt = (i: number): number => Math.hypot(H[Math.min(n * n - 1, i + 1)] - H[Math.max(0, i - 1)], H[Math.min(n * n - 1, i + n)] - H[Math.max(0, i - n)]) / (2 * cell);
    const open = (x: number, z: number): boolean => Math.abs(x) < half - 8 && Math.abs(z) < half - 8 && Math.hypot(x - px0, z - pz0) > L.yardRadius + 4 && !buildings.some((b) => Math.hypot(b.x - x, b.z - z) < 9);
    for (let k = 0; k < U.byTracks; k++) {
      const line = ways[Math.floor(rnd() * ways.length)];
      const [x, z] = offLine(line, rnd() * (line.length - 1), (rnd() < 0.5 ? 1 : -1) * between(U.off[0], U.off[1]));
      if (!open(x, z)) continue;
      const i = cellAt(x, z);
      if (wayDist[i] < 4.5 || water[i] < 3 || steepAt(i) > 0.6) continue;
      bushes.push([Math.round(x * 10) / 10, Math.round(z * 10) / 10, Math.round(between(0.6, 1.5) * 100) / 100, 0]);
    }
    for (let k = 0; k < U.byWater; k++) {
      const line = burns[Math.floor(rnd() * burns.length)];
      const p = line[Math.floor(rnd() * line.length)];
      const a = rnd() * Math.PI * 2;
      const d = between(U.bank[0], U.bank[1]);
      const x = p[0] + Math.cos(a) * d;
      const z = p[1] + Math.sin(a) * d;
      if (!open(x, z) || wayDist[cellAt(x, z)] < 4) continue;
      bushes.push([Math.round(x * 10) / 10, Math.round(z * 10) / 10, Math.round(between(0.7, 1.3) * 100) / 100, 1]);
    }
  }

  // The yard: a level, firm pad round where the truck stands.
  const yardAt = L.yard;
  const [px, pz] = mainWay[yardAt];
  const padH = profiles[MAIN][yardAt];
  for (let r = 0; r < n; r++) {
    const z = -half + r * cell;
    if (Math.abs(z - pz) > L.yardRadius + 10) continue;
    for (let c = 0; c < n; c++) {
      const x = -half + c * cell;
      const d = Math.hypot(x - px, z - pz);
      if (d > L.yardRadius + 9) continue;
      const i = r * n + c;
      let blend = Math.min(1, Math.max(0, 1 - (d - L.yardRadius) / 8));
      blend = blend * blend * (3 - 2 * blend);
      H[i] = H[i] * (1 - blend) + padH * blend;
      const inYard = Math.min(1, Math.max(0, 1 - (d - L.yardRadius) / 3));
      soft[i] = soft[i] * (1 - inYard) + 0.03 * inYard;
      if (inYard > 0.5) surface[i] = 1;
    }
  }
  // THE BARN (CONFIG.made.barn, sim/barn.ts): the home base, an open-fronted barn beside the road
  // through the yard, facing it. Where: the first of a few places either side of the road, along
  // it from the yard's middle, whose whole floor is clear of every track, burn and building;
  // there the ground is made level with the yard's pad, firm, and gravelled. (No random numbers:
  // nothing else on the estate moves for it.)
  const BN = M.barn;
  let barn: { x: number; z: number; yaw: number } | null = null;
  {
    const dirAt = (at: number): [number, number] => {
      const k = Math.min(mainWay.length - 1, Math.max(0, at));
      const a = mainWay[Math.max(0, k - 2)];
      const b = mainWay[Math.min(mainWay.length - 1, k + 2)];
      const l = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1;
      return [(b[0] - a[0]) / l, (b[1] - a[1]) / l];
    };
    // A point of the barn's own frame (x across its front, z from its front to its back) in the estate.
    const frame = (at: number, side: number, back = 0): { x: number; z: number; yaw: number; ux: number; uz: number; fx: number; fz: number } => {
      const [dx, dz] = dirAt(at);
      // (The road's left, as `pose` reckons it: (dz, -dx).) The barn's back is away from the road.
      const bx = dz * side;
      const bz = -dx * side;
      const [rx, rz] = mainWay[Math.min(mainWay.length - 1, Math.max(0, at))];
      const x = rx + bx * (BN.gap + back + BN.depth / 2);
      const z = rz + bz * (BN.gap + back + BN.depth / 2);
      // Its open front faces the road: (-sin yaw, -cos yaw) = -back.
      return { x, z, yaw: Math.atan2(bx, bz), ux: Math.cos(Math.atan2(bx, bz)), uz: -Math.sin(Math.atan2(bx, bz)), fx: -bx, fz: -bz };
    };
    const covers = (f: ReturnType<typeof frame>, grow: number, each: (i: number, inside: number) => void): void => {
      const reach = Math.hypot(BN.width, BN.depth) / 2 + grow + cell;
      for (let r = Math.max(0, Math.floor((f.z - reach + half) / cell)); r <= Math.min(n - 1, Math.ceil((f.z + reach + half) / cell)); r++) {
        for (let c = Math.max(0, Math.floor((f.x - reach + half) / cell)); c <= Math.min(n - 1, Math.ceil((f.x + reach + half) / cell)); c++) {
          const ox = -half + c * cell - f.x;
          const oz = -half + r * cell - f.z;
          // (Its own axes: across, and back from the front: back = -f.)
          const lx = ox * f.ux + oz * f.uz;
          const lz = -(ox * f.fx + oz * f.fz);
          const out = Math.max(Math.abs(lx) - BN.width / 2, Math.abs(lz) - BN.depth / 2, 0);
          if (out <= grow) each(r * n + c, out);
        }
      }
    };
    // (The first seven places are the ones there always were; the rest, further along the road,
    // were added when one estate in twenty was found with no room for a barn by the yard. Tried
    // after the first seven, so no estate that had a barn has it anywhere else.)
    // (Last of all, set further back from the road: `back` m more.)
    const tries: [number, number][] = [];
    for (const back of [0, 8, 16]) for (const shift of [0, -6, 6, -12, 12, -18, 18, -24, 24, -30, 30, -36, 36, -42, 42, -48, 48, -54, 54, -60, 60]) tries.push([shift, back]);
    // Each place scored by what is in its way (a building near it counts heavily; then each grid
    // square of road or burn under it). The first with nothing in its way is taken; if there is
    // none (owner, 20 Nov 2026: "just need a shop and space for parts and trucks on every map"),
    // the one with least in its way: there is always a barn.
    let best: { f: ReturnType<typeof frame>; shift: number; back: number; bad: number } | null = null;
    for (const [shift, back] of tries) {
      for (const side of [-1, 1]) {
        const f = frame(yardAt + shift, side, back);
        let bad = buildings.some((b) => Math.hypot(b.x - f.x, b.z - f.z) < Math.hypot(BN.width, BN.depth) / 2 + 9) ? 1e6 : 0;
        covers(f, 1, (i) => {
          if (wayDist[i] < T.width / 2 + 0.6 || water[i] < 4) bad++;
        });
        if (!best || bad < best.bad) best = { f, shift, back, bad };
        if (!bad) break;
      }
      if (best && !best.bad) break;
    }
    if (best) {
      const { f, shift, back } = best;
      barn = { x: f.x, z: f.z, yaw: f.yaw };
      // (Level to a grid square and a half beyond its walls, so the ground drawn between the
      // grid's points cannot rise inside them; then blended into the hill.)
      const flatTo = cell * 1.5;
      covers(f, flatTo + BN.margin, (i, out) => {
        let blend = Math.min(1, Math.max(0, 1 - (out - flatTo) / BN.margin));
        blend = blend * blend * (3 - 2 * blend);
        // (Level with the yard's pad; one further along the road, with the road there.)
        const floor = Math.abs(shift) <= 18 && !back ? padH : profiles[MAIN][Math.min(mainWay.length - 1, Math.max(0, yardAt + shift))];
        H[i] = H[i] * (1 - blend) + floor * blend;
        if (out <= cell) {
          soft[i] = 0.03;
          surface[i] = 1;
        }
      });
    }
  }
  /** Whether (x, z) is on the barn's floor, or within `grow` m of it. */
  const inBarn = (x: number, z: number, grow: number): boolean => {
    if (!barn) return false;
    const ox = x - barn.x;
    const oz = z - barn.z;
    const lx = ox * Math.cos(barn.yaw) - oz * Math.sin(barn.yaw);
    const lz = ox * Math.sin(barn.yaw) + oz * Math.cos(barn.yaw);
    return Math.abs(lx) < BN.width / 2 + grow && Math.abs(lz) < BN.depth / 2 + grow;
  };
  // Heights are kept from the estate's lowest point up.
  let low = Infinity;
  for (let i = 0; i < H.length; i++) low = Math.min(low, H[i]);
  for (let i = 0; i < H.length; i++) H[i] -= low;

  // ---- 5. what stands there -----------------------------------------------------------------------
  /** A place on a line: `at` m along it and `side` m to its left; and the heading there (rad about +y, 0 north). */
  const pose = (line: P2[], at: number, side = 0): { x: number; z: number; yaw: number } => {
    const i = Math.min(line.length - 2, Math.max(1, Math.round(at)));
    let dx = line[i + 1][0] - line[i - 1][0];
    let dz = line[i + 1][1] - line[i - 1][1];
    const l = Math.hypot(dx, dz) || 1;
    dx /= l;
    dz /= l;
    return { x: line[i][0] + dz * side, z: line[i][1] - dx * side, yaw: Math.atan2(-dx, -dz) };
  };
  const anchors: Anchor[] = [];
  const A = M.anchors;
  const tree = (line: P2[], at: number, side: number): void => {
    const p = pose(line, at, side);
    if (Math.abs(p.x) > half - 10 || Math.abs(p.z) > half - 10) return;
    if (Math.hypot(p.x - px, p.z - pz) < L.yardRadius + 6) return;
    if (inBarn(p.x, p.z, 3)) return;
    const i = Math.round((p.z + half) / cell) * n + Math.round((p.x + half) / cell);
    if (water[i] < 6) return;
    anchors.push({ id: `tree-${anchors.length + 1}`, kind: 'tree', x: Math.round(p.x * 100) / 100, z: Math.round(p.z * 100) / 100 });
  };
  for (const line of ways) for (let at = 40, j = 0; at < line.length - 20; at += A.every, j++) tree(line, at, A.off * (j % 2 ? 1 : -1));
  for (const [at, side] of [[bogTo + 9, A.off], [bogTo + 9, -A.off], [bogTo + 24, A.off * 0.9]]) tree(mainWay, at, side);
  for (const at of mires) for (const [d, side] of [[M.hazards.mire.length + 8, A.off], [M.hazards.mire.length + 8, -A.off], [-10, A.off]]) tree(mainWay, at + d, side);
  for (const [x, z] of wantTrees) if (Math.abs(x) < half - 10 && Math.abs(z) < half - 10) anchors.push({ id: `tree-${anchors.length + 1}`, kind: 'tree', x: Math.round(x * 100) / 100, z: Math.round(z * 100) / 100 });
  const gate = (at: number, label: string) => {
    const p = pose(mainWay, at);
    return { x: p.x, z: p.z, yaw: p.yaw, width: 4.6, label };
  };
  // The plantation: in blocks, near the tracks, clear of them, of the yard and of the burns.
  const trees: [number, number, number][] = [];
  const P = M.trees;
  // (No trees above the tree line: a share of the estate's height.)
  let highest = 0;
  for (let i = 0; i < H.length; i++) highest = Math.max(highest, H[i]);
  const treeLine = highest * P.treeLine;
  const near = new Uint8Array(n * n);
  for (const line of ways) nearLine(line, P.within, (i) => (near[i] = 1), 12);
  for (let z = -half + 6; z < half - 6; z += P.spacing) {
    for (let x = -half + 6; x < half - 6; x += P.spacing) {
      const tx = x + (rnd() - 0.5) * 0.8 * P.spacing;
      const tz = z + (rnd() - 0.5) * 0.8 * P.spacing;
      const size = 0.75 + rnd() * 0.55;
      const i = Math.min(n - 1, Math.round((tz + half) / cell)) * n + Math.min(n - 1, Math.round((tx + half) / cell));
      if (!near[i] || wayDist[i] < P.clear || water[i] < P.clear || Math.hypot(tx - px, tz - pz) < P.yardClear) continue;
      if (noise(seed, 9, tx, tz, P.block) < P.cover) continue;
      if (H[i] > treeLine) continue;
      if (buildings.some((b) => Math.abs(b.x - tx) < 13 && Math.abs(b.z - tz) < 13)) continue;
      if (anchors.some((a) => Math.abs(a.x - tx) < 3 && Math.abs(a.z - tz) < 3)) continue;
      trees.push([Math.round(tx * 10) / 10, Math.round(tz * 10) / 10, Math.round(size * 100) / 100]);
    }
  }
  const start = pose(mainWay, yardAt);
  const bench = pose(mainWay, L.benchAt, L.benchSide);
  let fx = start.x - bench.x;
  let fz = start.z - bench.z;
  const fl = Math.hypot(fx, fz) || 1;
  fx /= fl;
  fz /= fl;
  const shedYaw = Math.atan2(-fx, -fz);
  const far = pose(mainWay, gateAt);
  // The second truck: abandoned on the hill track near its far end, beyond the gate (if the
  // track goes on that far). The map only knows roughly where.
  const X = M.lost;
  let lost: Region['lost'] = null;
  /** Young trees grown up round a wreck in the bushes (drawn, not solid: she pushes through them). */
  const grown: [number, number, number][] = [];
  {
    // (Where the hill track stops at the gate, she is left far up the valley track instead.)
    const west = ways[MAIN - 2];
    const at = LONG || mainWay.length - gateAt > 150 ? pose(mainWay, mainWay.length - 1 - X.fromEnd) : pose(west, Math.min(west.length - 2, 260));
    const bearing = rnd() * Math.PI * 2;
    const off = rnd() * X.off;
    // How she is found, by the estate: standing on the track; in an old byre beside it, nose
    // out toward it; or off it in the bushes, with young trees grown up round her.
    // (Its own run of chances, so that the rest of the estate is as it was before wrecks were found in different ways.)
    let fs = (seed * 9301 + 49297) % 233280;
    const chance = (): number => (fs = (fs * 9301 + 49297) % 233280) / 233280;
    const pick = chance();
    let found = { x: at.x, z: at.z, yaw: at.yaw, find: 'hill' as 'hill' | 'byre' | 'bushes' };
    const onHill = LONG || mainWay.length - gateAt > 150;
    const along = mainWay.length - 1 - X.fromEnd;
    if (onHill && pick > 0.34) {
      const side = chance() < 0.5 ? 1 : -1;
      if (pick > 0.67) {
        // The first place by the track, back from its top, where a byre can stand.
        for (const [back, sd] of [[0, side], [0, -side], [-28, side], [-28, -side], [-56, side], [-56, -side]]) {
          const before = buildings.length;
          build('byre', mainWay, along + back, sd * X.byreOff);
          const b = buildings[before];
          // (She stands in it facing the way it faces: its open front and the track.)
          if (b) {
            found = { x: b.x, z: b.z, yaw: b.yaw, find: 'byre' };
            break;
          }
        }
      } else {
        const [x, z] = offLine(mainWay, along, side * X.bushOff);
        if (water[cellAt(x, z)] > 8) {
          found = { x: Math.round(x * 10) / 10, z: Math.round(z * 10) / 10, yaw: at.yaw + (chance() - 0.5) * 1.2, find: 'bushes' };
          for (let k = 0; k < X.bushes; k++) {
            const a = chance() * Math.PI * 2;
            const d = 2.2 + chance() * 3.6;
            bushes.push([Math.round((x + Math.cos(a) * d) * 10) / 10, Math.round((z + Math.sin(a) * d) * 10) / 10, Math.round((1.0 + chance() * 0.9) * 100) / 100, 0]);
          }
          // (Young trees too, where trees grow at all: not above the tree line.)
          if (H[cellAt(x, z)] <= treeLine) {
            for (let k = 0; k < X.saplings; k++) {
              const a = chance() * Math.PI * 2;
              const d = 2.6 + chance() * 2.6;
              grown.push([Math.round((x + Math.cos(a) * d) * 10) / 10, Math.round((z + Math.sin(a) * d) * 10) / 10, Math.round((0.35 + chance() * 0.25) * 100) / 100]);
            }
          }
        }
      }
    }
    lost = { ...found, seen: { x: found.x + Math.cos(bearing) * off, z: found.z + Math.sin(bearing) * off, r: X.ring / 2 } };
  }
  // ---- 5b. THE RECOVERY JOBS: two more trucks in trouble (CONFIG.made.jobs) ------------------------
  const JB = M.jobs;
  const jobs: Region['jobs'] = [];
  const seenNear = (x: number, z: number): { x: number; z: number; r: number } => {
    const bearing = rnd() * Math.PI * 2;
    const off = rnd() * JB.off;
    return { x: x + Math.cos(bearing) * off, z: z + Math.sin(bearing) * off, r: JB.ring / 2 };
  };
  /** The ground's rise per metre at a place, eastward and southward. */
  const gradAt = (x: number, z: number): [number, number] => {
    const i = cellAt(x, z);
    return [(H[Math.min(n * n - 1, i + 1)] - H[Math.max(0, i - 1)]) / (2 * cell), (H[Math.min(n * n - 1, i + n)] - H[Math.max(0, i - n)]) / (2 * cell)];
  };
  const stand = (x: number, z: number): void => {
    anchors.push({ id: `tree-${anchors.length + 1}`, kind: 'tree', x: Math.round(x * 100) / 100, z: Math.round(z * 100) / 100 });
  };
  if (!LONG) {
    // Bogged: she left a valley road and drove into a bog. The first place along the valley
    // roads that is far enough from the yard, level, off every track, away from water and
    // buildings. She faces away from the road, as she drove in.
    const B = JB.bog;
    let done = false;
    // (Strictly first; then, on an estate with no such place, on steeper ground and nearer home.)
    for (const [slope, fromYard, lines] of [[B.slope, B.fromYard, [ways[MAIN - 1], ways[MAIN - 2]]], [B.slope * 2, B.fromYard * 0.7, [ways[MAIN - 1], ways[MAIN - 2], mainWay]], [B.slope * 4, B.fromYard * 0.5, ways]] as [number, number, P2[][]][])
    for (const line of lines) {
      if (!line || done) continue;
      for (let at = Math.round(line.length * 0.2); at < line.length - 60 && !done; at += 12) {
        for (const side of [1, -1]) {
          const [x, z] = offLine(line, at, side * B.off);
          const i = cellAt(x, z);
          const [gx, gz] = gradAt(x, z);
          if (Math.abs(x) > half - 120 || Math.abs(z) > half - 120) continue;
          if (Math.hypot(x - px, z - pz) < fromYard || wayDist[i] < B.off - 4 || water[i] < B.radius + 8 || Math.hypot(gx, gz) > slope) continue;
          if (lost && Math.hypot(x - lost.x, z - lost.z) < 120) continue;
          if (buildings.some((b) => Math.hypot(b.x - x, b.z - z) < 30)) continue;
          // The bog itself: softest in the middle, firming to its edge.
          for (let dz = -B.radius; dz <= B.radius; dz += cell) {
            for (let dx = -B.radius; dx <= B.radius; dx += cell) {
              const d = Math.hypot(dx, dz) / B.radius;
              if (d > 1) continue;
              const j = cellAt(x + dx, z + dz);
              const deep = Math.min(1, (1 - d) / 0.4);
              soft[j] = Math.max(soft[j], B.softness * deep);
              if (deep > 0.5) surface[j] = 3;
            }
          }
          const [tx, tz] = offLine(line, at, 0);
          jobs.push({ id: 'truck-bogged', kind: 'bogged', x: Math.round(x * 10) / 10, z: Math.round(z * 10) / 10, yaw: Math.atan2(-(x - tx), -(z - tz)), roll: 0, seen: seenNear(x, z), note: 'one bogged to the axles' });
          // Trees to winch from, on the firm ground by the road either side of her way in, and one across the road.
          for (const [along, off] of [[-9, side * 5.5], [9, side * 5.5], [0, -side * 6]]) stand(...offLine(line, at + along, off));
          done = true;
          break;
        }
      }
    }
  }
  if (!LONG) {
    // Rolled: she went off the hill track beyond the far gate, where the ground falls away
    // beside it, and lies on her side below it, her wheels toward the track.
    const R = JB.rolled;
    const from = gateAt + R.clear;
    const to = mainWay.length - 1 - 110;
    let best: { x: number; z: number; at: number; side: number; score: number } | null = null;
    const begin = from + rnd() * Math.max(0, to - from) * 0.5;
    for (let at = begin; at < to; at += 9) {
      if (hazards.some((h) => Math.abs(h.at - at) < 45)) continue;
      for (const side of [1, -1]) {
        const [x, z] = offLine(mainWay, at, side * R.off);
        const [tx, tz] = offLine(mainWay, at, 0);
        const fall = H[cellAt(tx, tz)] - H[cellAt(x, z)];
        if (water[cellAt(x, z)] < 10 || wayDist[cellAt(x, z)] < R.off - 3) continue;
        // (The first place with a fair fall; failing that, the place that falls most.)
        const score = fall >= R.drop[0] && fall <= R.drop[1] ? 100 - (at - begin) / 100 : Math.min(fall, R.drop[1]) - Math.max(0, fall - R.drop[1]);
        if (!best || score > best.score) best = { x, z, at, side, score };
      }
      if (best && best.score > 50) break;
    }
    if (best && to > from) {
      const { x, z, at, side } = best;
      const [tx, tz] = offLine(mainWay, at, 0);
      // Downhill here: away from the track. Her right side is put that way and she is laid on it.
      const l = Math.hypot(x - tx, z - tz) || 1;
      const dx = (x - tx) / l;
      const dz = (z - tz) / l;
      jobs.push({ id: 'truck-rolled', kind: 'rolled', x: Math.round(x * 10) / 10, z: Math.round(z * 10) / 10, yaw: Math.atan2(-dz, dx), roll: Math.PI / 2, seen: seenNear(x, z), note: 'one went over the edge' });
      // Trees above her, across the track, to hold the winching truck or to winch from.
      for (const along of [-8, 8]) stand(...offLine(mainWay, at + along, -side * 6));
    }
  }
  if (!LONG) {
    // A TANK (run 4, H2; CONFIG.made.jobs.tank): left where an exercise ended, out on open ground
    // far from any built way: the hardest job on the place. Her place is found on a random
    // stream of its own (so no estate made before her moves): the first of many tried that is
    // far enough from the ways and the yard, nearly level, dry, and clear of everything else.
    const K = JB.tank;
    const krnd = random((seed ^ 0x7a4c0b17) >>> 0);
    for (let tries = 0; tries < K.tries; tries++) {
      const x = (krnd() * 2 - 1) * (half - 150);
      const z = (krnd() * 2 - 1) * (half - 150);
      const i = cellAt(x, z);
      const [gx, gz] = gradAt(x, z);
      if (water[i] < 30 || Math.hypot(gx, gz) > K.slope || Math.hypot(x - px, z - pz) < K.fromYard) continue;
      // (Nor in a crater's tarn: richer worlds, W3, found one standing seven metres under water.)
      if (tarns.some((t) => Math.hypot(x - t.x, z - t.z) < t.r + 15)) continue;
      // (How far the nearest built way is: every way's points, a few apart.)
      let way = Infinity;
      for (const line of ways) if (line) for (let k = 0; k < line.length; k += 4) way = Math.min(way, Math.hypot(line[k][0] - x, line[k][1] - z));
      if (way < K.off[0] || way > K.off[1]) continue;
      if ((lost && Math.hypot(x - lost.x, z - lost.z) < K.clear) || jobs.some((j) => Math.hypot(j.x - x, j.z - z) < K.clear) || buildings.some((b) => Math.hypot(b.x - x, b.z - z) < 40)) continue;
      const bearing = krnd() * Math.PI * 2;
      const off = krnd() * JB.off;
      jobs.push({ id: 'truck-tank', kind: 'tank', x: Math.round(x * 10) / 10, z: Math.round(z * 10) / 10, yaw: krnd() * Math.PI * 2, roll: 0, seen: { x: x + Math.cos(bearing) * off, z: z + Math.sin(bearing) * off, r: JB.ring / 2 }, note: 'a tank, left out on the hill' });
      break;
    }
  }
  // (The long route's: a Ranger left at the head of the dead end, with a fault that is mended there, so she can be driven on.)
  // (And one at the old depot beyond the deep ford: a job of whatever class her place deals.)
  for (const b of lbranches) {
    if (b.kind === 'loop') continue;
    const p = pose(b.pts, b.pts.length - 9);
    const at = { x: Math.round(p.x * 10) / 10, z: Math.round(p.z * 10) / 10, yaw: p.yaw + Math.PI, roll: 0, seen: seenNear(p.x, p.z) };
    if (b.kind === 'dead') jobs.push({ id: 'truck-glen', kind: 'depot', ...at, note: 'one left up a side glen', cls: 1 });
    else jobs.push({ id: 'truck-depot', kind: 'depot', ...at, note: 'one at the old depot, over the river' });
  }
  // (Nothing grows or lies where they are.)
  const clearOfJobs = (x: number, z: number, r: number): boolean => !jobs.some((j) => Math.hypot(j.x - x, j.z - z) < r);

  // ---- 6. SIDE TRAILS: old ways off the built tracks (CONFIG.made.trails) -------------------------
  // Ways over the hill that nobody grades: two wheel marks with grass between, over the ground
  // as it lies (nothing cut or filled, so they climb steeper and bend tighter than the tracks,
  // and ford a burn where they meet it). Two sorts:
  //   spurs      from a track out to somewhere worth the drive: up a landform, to a cairn on a
  //              top with the view, to a shieling's ruin by a burn;
  //   shortcuts  across the neck of a long loop of a track: shorter, steeper and rougher than the way round.
  // (With random numbers of their own, so all made before them is as it was without them.)
  const TR = M.trails;
  const trnd = random((seed ^ 0x5eed7a11) >>> 0);
  const trails: NonNullable<Region['trails']> = [];
  const toCoarse = (x: number, z: number): number => Math.min(m - 2, Math.max(1, Math.round((z + half) / cc))) * m + Math.min(m - 2, Math.max(1, Math.round((x + half) / cc)));
  // The ground the tracks use, on the coarse grid: a trail keeps off it, but where it leaves and where it joins.
  const onTrack = new Set<number>();
  for (const line of ways) for (let k = 0; k < line.length; k += 4) onTrack.add(toCoarse(line[k][0], line[k][1]));
  const trackNear = (x: number, z: number): { d: number; at: P2 } => {
    let best = { d: Infinity, at: [0, 0] as P2 };
    for (const line of ways) {
      for (let k = 0; k < line.length; k += 4) {
        const d = Math.hypot(line[k][0] - x, line[k][1] - z);
        if (d < best.d) best = { d, at: line[k] };
      }
    }
    return best;
  };
  // How far every coarse point is from a track, roughly (spread outward from the tracks' own
  // points, a step at a time): for looking over the whole estate for places well away from them.
  const fromTrack = new Float32Array(m * m).fill(1e6);
  {
    let front = [...onTrack];
    for (const i of front) fromTrack[i] = 0;
    while (front.length) {
      const next: number[] = [];
      for (const i of front) {
        const c = i % m;
        const r = Math.floor(i / m);
        for (let dr = -1; dr <= 1; dr++) {
          for (let dc = -1; dc <= 1; dc++) {
            if ((!dr && !dc) || c + dc < 0 || c + dc >= m || r + dr < 0 || r + dr >= m) continue;
            const j = (r + dr) * m + c + dc;
            const d = fromTrack[i] + Math.hypot(dr, dc) * cc;
            if (d < fromTrack[j] - 1e-3) {
              fromTrack[j] = d;
              next.push(j);
            }
          }
        }
      }
      front = next;
    }
  }
  // (Soft ground costs a trail more, so it skirts the worst bog as a shepherd would.)
  const softCost = (j: number): number => {
    const [x, z] = cPoint(j);
    return Math.max(0, soft[cellAt(x, z)] - TR.softFrom) * TR.softCost;
  };
  const trailDist = new Float32Array(n * n).fill(1e6);
  const taken = new Set<number>();
  /** Lays a trail from one coarse point to another, if a fair one can be found: true if laid. */
  const lay = (a: number, b: number, kind: 'spur' | 'shortcut', name: string, under = Infinity): boolean => {
    const avoid = new Set<number>([...onTrack, ...taken]);
    for (const e of [a, b]) for (let dr = -2; dr <= 2; dr++) for (let dc = -2; dc <= 2; dc++) avoid.delete(e + dr * m + dc);
    const path = cheapest(a, b, -1, avoid, TR, softCost);
    if (path.length < 4 || path[path.length - 1] !== b) return false;
    let line = asLine(path);
    if (lengthOf(line) > under) return false;
    // Its heights: the ground's, but nowhere steeper than `steepest`. Where the ground is
    // (a track's bank, a burn's side, a crag) the trail is dug in or banked up; where that
    // would take more than `dig` m, a spur ends at the foot of the climb and a shortcut is not laid.
    const raw = line.map(([x, z]) => heightAt(x, z));
    const profile = Float32Array.from(raw, (_, i) => {
      let sum = 0;
      for (let j = i - 3; j <= i + 3; j++) sum += raw[Math.min(raw.length - 1, Math.max(0, j))];
      return sum / 7;
    });
    for (let i = 1; i < profile.length; i++) profile[i] = Math.min(profile[i - 1] + TR.steepest, Math.max(profile[i - 1] - TR.steepest, profile[i]));
    for (let i = profile.length - 2; i >= 0; i--) profile[i] = Math.min(profile[i + 1] + TR.steepest, Math.max(profile[i + 1] - TR.steepest, profile[i]));
    const tooDeep = profile.findIndex((y, i) => Math.abs(y - raw[i]) > TR.dig);
    if (tooDeep >= 0) {
      if (kind === 'shortcut' || tooDeep < TR.spur[0]) return false;
      line = line.slice(0, tooDeep - 12);
    }
    // Not through a building, nor near a truck in trouble.
    if (line.some(([x, z], k) => k % 3 === 0 && (buildings.some((bd) => Math.hypot(bd.x - x, bd.z - z) < 9) || jobs.some((jb) => Math.hypot(jb.x - x, jb.z - z) < 20) || (lost && Math.hypot(lost.x - x, lost.z - z) < 20)))) return false;
    nearLine(line, 4.2, (i, d, along) => {
      const off = profile[along] - raw[along];
      if (Math.abs(off) < 0.03) return;
      let blend = Math.min(1, Math.max(0, 1 - (d - 1.7) / 2.5));
      blend = blend * blend * (3 - 2 * blend);
      H[i] += off * blend;
    }, 1);
    for (const i of path) for (let dr = -1; dr <= 1; dr++) for (let dc = -1; dc <= 1; dc++) taken.add(i + dr * m + dc);
    // Worn in: the wheel marks a little firmer than the ground either side.
    nearLine(line, TR.clear + 1, (i, d) => {
      trailDist[i] = Math.min(trailDist[i], d);
      if (d < 1.6) soft[i] *= 1 - TR.packed;
    }, 1);
    trails.push({ pts: line.map(([x, z]) => [Math.round(x * 10) / 10, Math.round(z * 10) / 10] as [number, number]), kind, name });
    return true;
  };
  // Spurs. Where to: the landforms first (the crater's rim, not its tarn), then a cairn on the
  // highest ground well away from any track, then a shieling by a side burn.
  {
    const goals: { x: number; z: number; then?: () => void }[] = [];
    for (const f of landforms) {
      if (f.kind === 'gorge') continue;
      let [x, z] = [f.x, f.z];
      if (f.kind === 'crater') {
        const t = trackNear(x, z).at;
        const l = Math.hypot(t[0] - x, t[1] - z) || 1;
        [x, z] = [x + ((t[0] - x) / l) * f.r * 0.85, z + ((t[1] - z) / l) * f.r * 0.85];
      }
      goals.push({ x, z });
    }
    const clearOf = (x: number, z: number, r: number): boolean => goals.every((g) => Math.hypot(g.x - x, g.z - z) > r) && Math.abs(x) < half - 150 && Math.abs(z) < half - 150;
    let top = -1;
    for (let j = 0; j < m * m; j++) {
      const [x, z] = cPoint(j);
      if (!clearOf(x, z, 300) || cSlope(j % m, Math.floor(j / m)) > 0.3) continue;
      const d = fromTrack[j];
      if (d < TR.spur[0] + 100 || d > TR.spur[1]) continue;
      if (top < 0 || coarse[j] > coarse[top]) top = j;
    }
    if (top >= 0) {
      const [x, z] = cPoint(top);
      goals.push({ x, z, then: () => { buildings.push({ kind: 'cairn', x, z, yaw: trnd() * Math.PI * 2 }); built.push({ x, z: z + 12, name: 'Cairn' }); } });
    }
    for (let tries = 0; tries < 400; tries++) {
      const j = Math.floor(trnd() * m * m);
      const [x, z] = cPoint(j);
      if (burnDist[j] < 14 || burnDist[j] > 32 || cSlope(j % m, Math.floor(j / m)) > 0.12 || !clearOf(x, z, 300)) continue;
      const d = fromTrack[j];
      if (d < TR.spur[0] + 50 || d > TR.spur[1]) continue;
      goals.push({ x, z, then: () => { buildings.push({ kind: 'ruin', x, z, yaw: trnd() * Math.PI * 2 }); built.push({ x, z: z + 12, name: 'Shieling' }); } });
      break;
    }
    // (In a shuffled order, so a different estate's spurs go to different sorts of place.)
    for (let k = goals.length - 1; k > 0; k--) {
      const q = Math.floor(trnd() * (k + 1));
      [goals[k], goals[q]] = [goals[q], goals[k]];
    }
    let laid = 0;
    for (const g of goals) {
      if (laid >= TR.spurs) break;
      const from = trackNear(g.x, g.z);
      if (from.d < TR.spur[0] || from.d > TR.spur[1] || Math.hypot(from.at[0] - px, from.at[1] - pz) < TR.yardClear) continue;
      if (lay(toCoarse(from.at[0], from.at[1]), toCoarse(g.x, g.z), 'spur', '')) {
        g.then?.();
        laid++;
      }
    }
  }
  // Shortcuts: across the neck of each track's longest loop.
  {
    const SC = TR.shortcut;
    const necks: { w: number; i: number; j: number; ratio: number }[] = [];
    ways.forEach((line, w) => {
      let best: { w: number; i: number; j: number; ratio: number } | null = null;
      for (let i = 0; i < line.length; i += 15) {
        if (Math.hypot(line[i][0] - px, line[i][1] - pz) < TR.yardClear) continue;
        for (let j = i + SC.loop; j < line.length; j += 15) {
          const d = Math.hypot(line[j][0] - line[i][0], line[j][1] - line[i][1]);
          if (d < SC.gap[0] || d > SC.gap[1]) continue;
          const ratio = (j - i) / d;
          if (ratio >= SC.ratio && (!best || ratio > best.ratio)) best = { w, i, j, ratio };
        }
      }
      if (best) necks.push(best);
    });
    necks.sort((a, b) => b.ratio - a.ratio);
    let laid = 0;
    for (const k of necks) {
      if (laid >= TR.shortcuts) break;
      const line = ways[k.w];
      if (lay(toCoarse(line[k.i][0], line[k.i][1]), toCoarse(line[k.j][0], line[k.j][1]), 'shortcut', 'rough way', (k.j - k.i) * SC.saves)) laid++;
    }
  }
  // (Nothing grows on a trail's wheel marks.)
  const clearOfTrails = (x: number, z: number): boolean => trailDist[cellAt(x, z)] > TR.clear;

  // THE SEA (W4; CONFIG.made.sea, the coastal country's): the estate's east edge, where the
  // river runs out, is a shore. Over the last `band` m the open ground is cut down toward
  // `depth` m under the sea's `level`; the tracks keep their height (causeways over the sands),
  // and the yard, the barn and the trucks in trouble are kept `keep` m clear. Its shore, up to
  // `beach` m above the sea, is sand.
  let seaLevel: number | null = null;
  if (M.sea.on) {
    const S = M.sea;
    seaLevel = S.level;
    const keepOut: P2[] = [[px, pz], ...jobs.map((j) => [j.x, j.z] as P2), ...(lost ? [[lost.x, lost.z] as P2] : [])];
    for (let r = 0; r < n; r++) {
      for (let c = 0; c < n; c++) {
        const x = -half + c * cell;
        const z = -half + r * cell;
        const t = (x - (half - S.band)) / S.band;
        if (t <= 0) continue;
        const i = r * n + c;
        // (Full depth from `full` of the way across the band: a shore, then open sea.)
        const u = Math.min(1, t / S.full);
        let k = u * u * (3 - 2 * u);
        // (Not the tracks: they run out over the sands; nor the yard or a wreck.)
        k *= Math.min(1, Math.max(0, (wayDist[i] - 6) / 18));
        for (const [qx, qz] of keepOut) k *= Math.min(1, Math.max(0, (Math.hypot(x - qx, z - qz) - S.keep) / 40));
        const want = S.level - S.depth;
        if (H[i] > want) H[i] = H[i] * (1 - k) + Math.min(H[i], want) * k;
      }
    }
    for (let i = 0; i < H.length; i++) {
      if (H[i] < S.level + S.beach) {
        soft[i] = Math.max(soft[i], S.sand);
        if (surface[i] === 0) surface[i] = 3;
      }
    }
  }
  // ---- 7. PLACES WORTH FINDING, AND WRECKS WITH A STORY (W5; CONFIG.made.places) -----------------
  // On a random stream of their own (nothing made before them moves):
  //   the OLD DEPOT: a concrete yard off a track with its shed and hut, a truck left standing in front;
  //   VIEWPOINTS: a cairn on the highest ground beside a track or trail;
  //   the OLD ROAD: from a track down to the river where no crossing is, behind a closed field
  //   gate, ending at an OLD BRIDGE that has fallen in, and in the river below it, on her side,
  //   the truck that went in with it.
  const PL = M.places;
  const prnd = random((seed ^ 0x5f3d71a9) >>> 0);
  const pois: NonNullable<Region['pois']> = [];
  const fieldGates: NonNullable<Region['fieldGates']> = [];
  const ruined: NonNullable<Region['bridges']> = [];
  const oldRoads: { pts: [number, number][]; kind: 'spur'; name: string }[] = [];
  const clearOf = (x: number, z: number, d: number): boolean => Math.hypot(x - px0, z - pz0) > d && !buildings.some((b) => Math.hypot(b.x - x, b.z - z) < d * 0.5) && !jobs.some((j) => Math.hypot(j.x - x, j.z - z) < d) && !(lost && Math.hypot(lost.x - x, lost.z - z) < d);
  const levelPad = (x: number, z: number, r: number, level: number, concrete: boolean): void => {
    for (let dz = -r - 6; dz <= r + 6; dz += cell) {
      for (let dx = -r - 6; dx <= r + 6; dx += cell) {
        const d = Math.hypot(dx, dz);
        if (d > r + 6) continue;
        const k = cellAt(x + dx, z + dz);
        let blend = Math.min(1, Math.max(0, 1 - (d - r) / 6));
        blend = blend * blend * (3 - 2 * blend);
        H[k] = H[k] * (1 - blend) + level * blend;
        if (d < r) {
          soft[k] = Math.min(soft[k], PL.depot.softness);
          if (concrete) surface[k] = 2;
        }
      }
    }
  };
  // The old depot.
  {
    const D = PL.depot;
    for (let tries = 0; tries < D.tries; tries++) {
      const line = ways[Math.floor(prnd() * ways.length)];
      if (!line || line.length < 120) continue;
      const at = Math.round(30 + prnd() * (line.length - 60));
      const side = prnd() < 0.5 ? -1 : 1;
      const [x, z] = offLine(line, at, side * (D.radius + T.width / 2 + 1));
      if (Math.abs(x) > half - D.radius - 40 || Math.abs(z) > half - D.radius - 40 || water[cellAt(x, z)] < D.radius + 12 || !clearOf(x, z, D.clear)) continue;
      if (seaLevel !== null && heightAt(x, z) < seaLevel + 3) continue;
      const level = heightAt(x, z);
      let ok = true;
      for (let a = 0; a < 8 && ok; a++) if (Math.abs(heightAt(x + Math.cos((a * Math.PI) / 4) * D.radius, z + Math.sin((a * Math.PI) / 4) * D.radius) - level) > D.rise) ok = false;
      if (!ok) continue;
      levelPad(x, z, D.radius, level, true);
      // The shed at the back, its open front to the track; a hut beside it; the truck left in front.
      const toward = Math.atan2(line[at][0] - x, line[at][1] - z);
      const yaw = Math.atan2(-(line[at][0] - x), -(line[at][1] - z));
      const back = (dist: number, across: number): [number, number] => [x - Math.sin(toward) * dist + Math.cos(toward) * across, z - Math.cos(toward) * dist - Math.sin(toward) * across];
      const [sx, sz] = back(D.radius * 0.45, 0);
      buildings.push({ kind: 'barn', x: Math.round(sx * 100) / 100, z: Math.round(sz * 100) / 100, yaw: Math.round(yaw * 1000) / 1000 });
      const [hx, hz] = back(D.radius * 0.2, D.radius * 0.7);
      buildings.push({ kind: 'hut', x: Math.round(hx * 100) / 100, z: Math.round(hz * 100) / 100, yaw: Math.round(yaw * 1000) / 1000 });
      const [tx, tz] = back(-D.radius * 0.25, -D.radius * 0.2);
      jobs.push({ id: 'truck-depot', kind: 'depot', x: Math.round(tx * 10) / 10, z: Math.round(tz * 10) / 10, yaw: yaw + (prnd() - 0.5) * 0.6, roll: 0, seen: { x: x + (prnd() - 0.5) * 60, z: z + (prnd() - 0.5) * 60, r: JB.ring / 2 }, note: 'one left at the old depot' });
      // (Trees by the yard's edge to winch from, as every job has.)
      for (const a of [-1, 1]) stand(...back(0, a * (D.radius + 5)));
      pois.push({ kind: 'depot', name: 'The old depot', x, z, r: D.radius + 8 });
      built.push({ x, z: z + D.radius + 12, name: 'The old depot' });
      break;
    }
  }
  // Viewpoints: the highest points beside the tracks and trails, far apart.
  {
    const V = PL.view;
    const tops: [number, number, number][] = [];
    for (const line of [...ways, ...trails.map((t) => t.pts)]) for (let k = 0; k < line.length; k += 20) tops.push([line[k][0], line[k][1], heightAt(line[k][0], line[k][1])]);
    tops.sort((a, b) => b[2] - a[2]);
    for (const [x, z, h] of tops) {
      if (pois.filter((p) => p.kind === 'viewpoint').length >= V.count) break;
      if (pois.some((p) => Math.hypot(p.x - x, p.z - z) < V.apart) || !clearOf(x, z, 60) || Math.abs(x) > half - 60 || Math.abs(z) > half - 60) continue;
      const a = prnd() * Math.PI * 2;
      const cx = x + Math.cos(a) * V.off;
      const cz = z + Math.sin(a) * V.off;
      if (wayDist[cellAt(cx, cz)] < 8 || trailDist[cellAt(cx, cz)] < 10) continue;
      levelPad(cx, cz, 4, heightAt(cx, cz), false);
      buildings.push({ kind: 'cairn', x: Math.round(cx * 10) / 10, z: Math.round(cz * 10) / 10, yaw: prnd() * Math.PI * 2 });
      pois.push({ kind: 'viewpoint', name: `Viewpoint, ${Math.round(h)} m`, x, z, r: V.reach });
      built.push({ x: cx, z: cz + 14, name: 'Viewpoint' });
    }
  }
  // The old road, its gate, the fallen bridge, and the truck that went in with it.
  if (burns.length) {
    const O = PL.oldRoad;
    const river = resample(burns[0], 10).filter(([x, z]) => Math.abs(x) < half - 80 && Math.abs(z) < half - 80);
    const order = river.map((_, i) => i).sort(() => prnd() - 0.5);
    for (const i of order) {
      const [rx, rz] = river[i];
      if (wayDist[cellAt(rx, rz)] < O.clear || !clearOf(rx, rz, 80) || Math.hypot(rx - px0, rz - pz0) < O.fromYard) continue;
      if (bridgeSpans.some((b) => Math.hypot(ways[b.way][b.a][0] - rx, ways[b.way][b.a][1] - rz) < O.clear)) continue;
      if (seaLevel !== null && heightAt(rx, rz) < seaLevel + 1) continue;
      // The nearest point of a track within reach.
      let best: [number, number] | null = null;
      let bd: number = O.reach;
      for (const line of ways) for (let k = 0; k < line.length; k += 4) {
        const d = Math.hypot(line[k][0] - rx, line[k][1] - rz);
        if (d < bd) [bd, best] = [d, line[k]];
      }
      if (!best) continue;
      const [wx, wz] = best;
      const l = Math.hypot(rx - wx, rz - wz);
      const ux = (rx - wx) / l;
      const uz = (rz - wz) / l;
      // To the near bank, not into the river; no steeper than a lorry would have climbed.
      const bank = l - G.bedMain[0] - 3;
      if (bank < O.shortest) continue;
      const pts: [number, number][] = [];
      for (let d = 0; d <= bank; d += 1) pts.push([Math.round((wx + ux * d) * 10) / 10, Math.round((wz + uz * d) * 10) / 10]);
      let steep = 0;
      for (let k = 5; k < pts.length; k += 5) steep = Math.max(steep, Math.abs(heightAt(...pts[k]) - heightAt(...pts[k - 5])) / 5);
      if (steep > O.steepest) continue;
      // A road once: its wheel marks firm, the grass grown over the rest.
      nearLine(pts, 2.6, (k) => (soft[k] = Math.min(soft[k], O.softness)), 1);
      oldRoads.push({ pts, kind: 'spur', name: 'old road' });
      const yaw = Math.atan2(-ux, -uz);
      fieldGates.push({ id: 'gate-old', x: wx + ux * O.gateAt, z: wz + uz * O.gateAt, yaw, width: O.gateWidth });
      const [bx, bz] = pts[pts.length - 1];
      const fx = rx + ux * (G.bedMain[0] + 3);
      const fz = rz + uz * (G.bedMain[0] + 3);
      ruined.push({ id: 'bridge-old', x0: bx, z0: bz, y0: heightAt(bx, bz), x1: fx, z1: fz, y1: heightAt(fx, fz), width: O.width, limit: O.limit, ruined: true });
      // She went in with it: on her side in the river, a little downstream of where it stood.
      const sx = rx - uz * 4;
      const sz = rz + ux * 4;
      jobs.push({ id: 'truck-fell', kind: 'fell', x: Math.round(sx * 10) / 10, z: Math.round(sz * 10) / 10, yaw, roll: Math.PI / 2, seen: { x: rx + (prnd() - 0.5) * 80, z: rz + (prnd() - 0.5) * 80, r: JB.ring / 2 }, note: 'one went in with the old bridge' });
      // (Trees on the near bank to winch her out from.)
      for (const a of [-1, 1]) stand(bx - uz * a * 7 - ux * 12, bz + ux * a * 7 - uz * 12);
      pois.push({ kind: 'oldbridge', name: 'The old bridge', x: rx, z: rz, r: 30 });
      pois.push({ kind: 'gate', name: 'The old road', x: wx + ux * O.gateAt, z: wz + uz * O.gateAt, r: 12 });
      built.push({ x: rx, z: rz + 18, name: 'The old bridge (down)' });
      break;
    }
  }
  const onOldRoad = (x: number, z: number): boolean => oldRoads.some((r) => r.pts.some(([a, b], k) => k % 3 === 0 && Math.hypot(a - x, b - z) < 3.5));
  const nearOldRoad = (x: number, z: number): boolean => onOldRoad(x, z) || pois.some((p) => p.kind === 'depot' && Math.hypot(p.x - x, p.z - z) < p.r);

  // (The long route's old depot is a place worth finding, as an estate's is.)
  for (const b of lbranches) if (b.kind === 'hard') pois.push({ kind: 'depot', name: 'The old depot', x: b.pts[b.pts.length - 9][0], z: b.pts[b.pts.length - 9][1], r: 22 });
  const dry = (x: number, z: number): boolean => seaLevel === null || heightAt(x, z) > seaLevel + 0.3;
  const softness = new Uint8Array(n * n);
  for (let i = 0; i < soft.length; i++) softness[i] = Math.round(Math.min(1, Math.max(0, soft[i])) * 255);

  const streams = burns
    .map((line, k) => {
      // (W2) Its water: `deep` m over its bed, its surface eased along it. The bed is read
      // only where no track has been built over the channel (a ford's gravel and a track's
      // banks are not the bed), and taken straight through where one has. Drawn and modelled
      // as wide as the channel is at the water's height.
      const pts = resample(line, 5).filter(([x, z]) => Math.abs(x) < half - 3 && Math.abs(z) < half - 3);
      const [bw, bd] = LONG || k === 0 ? G.bedMain : G.bedSide;
      const deep = LONG || k === 0 ? M.water.main : M.water.side;
      const known = pts.map(([x, z]) => (wayDist[cellAt(x, z)] > (LONG ? 13 : 22) && !fordCut[cellAt(x, z)] ? Math.min(heightAt(x, z), heightAt(x + 1, z), heightAt(x - 1, z), heightAt(x, z + 1), heightAt(x, z - 1)) : null));
      const bed = known.map((h, i) => {
        if (h !== null) return h;
        let a = i;
        let b = i;
        while (a > 0 && known[a] === null) a--;
        while (b < known.length - 1 && known[b] === null) b++;
        const ha = known[a];
        const hb = known[b];
        if (ha === null && hb === null) return heightAt(pts[i][0], pts[i][1]);
        if (ha === null) return hb!;
        if (hb === null) return ha;
        return ha + ((hb - ha) * (i - a)) / (b - a);
      });
      // (Never higher than the lowest ground along it nearby: where only one side has a clean
      // stretch to read, at a burn's end, the far side's level is not carried to it.)
      for (let i = 0; i < bed.length; i++) if (known[i] === null) bed[i] = Math.min(bed[i], ...pts.slice(Math.max(0, i - 2), i + 3).map(([x, z]) => heightAt(x, z)));
      const surface = bed.map((_, i) => {
        const near = bed.slice(Math.max(0, i - 2), i + 3);
        return near.reduce((a, b) => a + b, 0) / near.length + deep;
      });
      return { pts, width: bw * Math.sqrt(Math.max(0.05, deep / bd)), surface, depth: deep, current: M.water.current[LONG || k === 0 ? 0 : 1] };
    })
    .filter((b) => b.pts.length > 3);
  // (The long route's fords, now the river's level is known: each lane's gravel laid right across the channel, `depth` under the water there.)
  for (const { pts, at, depth } of fordsWanted) {
    // (The river's surface near the crossing, and so the gravel's height at each point of the lane: it falls with the river.)
    const near: [number, number, number][] = [];
    for (const b of streams) b.pts.forEach(([x, z], i) => {
      if (Math.hypot(x - at[0], z - at[1]) < 110) near.push([x, z, b.surface[i]]);
    });
    if (!near.length) continue;
    let j = 0;
    for (let i = 1; i < pts.length; i++) if (Math.hypot(pts[i][0] - at[0], pts[i][1] - at[1]) < Math.hypot(pts[j][0] - at[0], pts[j][1] - at[1])) j = i;
    const seg = pts.slice(Math.max(0, j - 45), j + 46);
    const level = seg.map(([x, z]) => near.reduce((best, q) => (Math.hypot(q[0] - x, q[1] - z) < Math.hypot(best[0] - x, best[1] - z) ? q : best))[2] - depth);
    nearLine(seg, LG.gate.lane + 3, (i, d, along) => {
      // (Across the channel, and eased out up each bank over a few metres: a deep ford's way out is a ramp, not a step.)
      const w = (1 - sstep((d - LG.gate.lane + 1) / 3)) * (1 - sstep((water[i] - G.bedMain[0] - 1) / 8));
      if (w > 0) H[i] = Math.min(H[i], H[i] * (1 - w) + level[along] * w);
    }, 1);
  }
  // FORDS (W2): where each track crosses each burn (the middle of the crossing), the track's
  // heading there, and how deep the water stands over it as designed. For the depth posts and
  // the map; W3's bridges replace some.
  // BRIDGES (W3): each bridged crossing, its deck from bank to bank at the ground's height
  // there as it now stands, and its weight limit (tonnes).
  const bridges: NonNullable<Region['bridges']> = bridgeSpans.map(({ way, a, b }, k) => {
    const [x0, z0] = ways[way][a];
    const [x1, z1] = ways[way][b];
    const total = BR.limits.reduce((s, [, wgt]) => s + wgt, 0);
    let pick = hashAt((x0 + x1) / 2, (z0 + z1) / 2, 2) * total;
    let limit = BR.limits[BR.limits.length - 1][0];
    for (const [t, wgt] of BR.limits) if ((pick -= wgt) <= 0) {
      limit = t;
      break;
    }
    return { id: `bridge-${k}`, x0, z0, y0: heightAt(x0, z0), x1, z1, y1: heightAt(x1, z1), width: BR.width, limit };
  });
  const fords: Region['fords'] = [];
  for (const way of ways) {
    for (let k = 0; k < streams.length; k++) {
      const pts = streams[k].pts;
      let run: number[] = [];
      const close = (): void => {
        if (!run.length) return;
        const i = run[Math.floor(run.length / 2)];
        const a = way[Math.max(0, i - 3)];
        const b = way[Math.min(way.length - 1, i + 3)];
        const [x, z] = way[i];
        if (!fords.some((f) => Math.hypot(f.x - x, f.z - z) < 12) && !bridges.some((g) => Math.hypot((g.x0 + g.x1) / 2 - x, (g.z0 + g.z1) / 2 - z) < 20)) fords.push({ x, z, yaw: Math.atan2(-(b[0] - a[0]), -(b[1] - a[1])), burn: k });
        run = [];
      };
      for (let i = 0; i < way.length; i += 1) {
        const [x, z] = way[i];
        const near = pts.some(([px, pz]) => Math.abs(px - x) < 6 && Math.abs(pz - z) < 6 && Math.hypot(px - x, pz - z) < streams[k].width + 0.5);
        if (near) run.push(i);
        else close();
      }
      close();
    }
  }
  const region: Region = {
    id: 'made',
    name: `Estate ${seed}`,
    sizeX: S,
    sizeZ: S,
    cell,
    nx: n,
    nz: n,
    heights: H,
    softCell: cell,
    softNx: n,
    softNz: n,
    softness,
    surface,
    bareSoft: false,
    seaLevel,
    anchors: anchors.filter((a) => dry(a.x, a.z) && !onOldRoad(a.x, a.z)),
    signs: [],
    gates: [gate(L.gate, 'The yard gate'), gate(gateAt, 'The far gate')],
    // (None of the plantation where a wreck stands, in the open or in her byre; the young trees round the one in the bushes are hers.)
    trees: [...trees.filter(([x, z]) => dry(x, z) && !nearOldRoad(x, z) && !inBarn(x, z, 4) && clearOfJobs(x, z, 13) && clearOfTrails(x, z) && !(lost && lost.find !== 'hill' && Math.hypot(lost.x - x, lost.z - z) < 11)), ...grown],
    start,
    // (With a barn, the bench is in it, and there is no shed: sim/barn.ts.)
    bench: barn ? barnBench(barn) : { x: bench.x, z: bench.z, yaw: shedYaw },
    shed: barn ? null : { x: bench.x + fx * 0.9, z: bench.z + fz * 0.9, yaw: shedYaw },
    barn,
    lost,
    jobs,
    rocks: rocks.filter(([x, z, r]) => dry(x, z) && !nearOldRoad(x, z) && !inBarn(x, z, 3) && clearOfJobs(x, z, 12) && (trailDist[cellAt(x, z)] > r + 2 || wayDist[cellAt(x, z)] < 6) && Math.hypot(x - px, z - pz) > L.yardRadius + 10 && !buildings.some((b) => Math.hypot(b.x - x, b.z - z) < 10)),
    places: [
      ...landforms.map((f) => ({ x: f.x, z: f.z, name: PLACE_NAMES[f.kind] ?? f.kind })),
      ...hazards.map((h) => ({ x: mainWay[h.at][0], z: mainWay[h.at][1], name: PLACE_NAMES[h.kind] ?? h.kind })),
      ...built,
      ...named,
      // (W2: the river's fords, for the map.)
      ...fords.filter((f) => LONG || f.burn === 0).map((f) => ({ x: f.x, z: f.z, name: 'ford' })),
      ...bridges.map((g) => ({ x: (g.x0 + g.x1) / 2, z: (g.z0 + g.z1) / 2, name: `bridge ${g.limit} t` })),
      ...oldFords.map((f) => ({ x: f.at[0], z: f.at[1], name: 'old ford' })),
    ],
    buildings,
    // (W5: places worth finding, and the old road's field gate.)
    pois,
    fieldGates,
    streams,
    // (W3: the old fords beside the bridges, with their depth posts.)
    fords: [...fords, ...oldFords.map((f) => ({ x: f.at[0], z: f.at[1], yaw: f.yaw, burn: 0 }))],
    bridges: [...bridges, ...ruined],
    tarns: tarns.map((t) => ({ x: t.x, z: t.z, r: t.r * 0.8, y: H[cellAt(t.x, t.z)] + 1.1 })),
    bushes: bushes.filter(([x, z]) => dry(x, z) && !nearOldRoad(x, z) && !inBarn(x, z, 2) && clearOfJobs(x, z, 9) && clearOfTrails(x, z) && !(lost && lost.find === 'byre' && Math.hypot(lost.x - x, lost.z - z) < 8)),
    finish: { x: far.x, z: far.z, r: 14 },
    lanes: [],
    credits: '',
    ways,
    trails,
    // (W5: the old roads down to the old bridges: ways of their own, drawn and mapped as trails.)
    oldRoads: oldRoads.map((r) => r.pts),
    // (W3: the old fords beside the bridges: ways of their own, as rough as trails.)
    oldFords: oldFords.map((f) => f.pts.map(([x, z]) => [Math.round(x * 10) / 10, Math.round(z * 10) / 10] as [number, number])),
  };
  const long = LONG ? { axis, gates: lgates.map((gt) => ({ kind: gt.kind, at: axis[gt.at], hard: gt.hard, lanes: gt.lanes.map((l) => ({ kind: l.kind, pts: l.pts, depth: l.depth, length: l.length })) })), branches: lbranches } : undefined;
  return { region, seed, route, ways, burns, landforms, hazards, long };
}
