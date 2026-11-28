import { CONFIG } from '../config';
import { len2 } from '../core/math';
import { goer, gradeLine, type Rating } from './access';
import { POWERED, SPECS } from './specs';
import { groundHeight, surfaceAt } from './terrain';
import { waterDepth } from './water';
import { groundSoftness, type WeatherState } from './weather';

/**
 * A LINE ON THE MAP TABLE, MEASURED (docs/REAL_PLACES_PLAN.md R3; CONFIG.mapTable.measure).
 *
 * A line drawn on the table is a way someone means to drive. It is read as a driver reads a map
 * with a ruler: sampled every `every` m along it, the ground's own heights under each point give
 * its length over the ground, how much it climbs and drops, and its steepest pitch (the rise over
 * `pitch` m of it: a hand's wobble on the paper is shorter than that, a hill is not). Every stretch
 * in water deeper than `ford` is a ford (one for each crossing, with its deepest point); ground
 * softer than `soft` as the weather has left it is counted as soft; ground that is no made way is
 * off the tracks. Then each kind of vehicle there is grades it (sim/access.ts `gradeLine`, the same
 * rules the access ratings use): the worst stretch, and what makes it so.
 *
 * Nothing here forbids a route: it says how hard it is, as the access ratings do (RULES.md).
 */
export interface KindGrade {
  kind: string;
  name: string;
  rating: Rating;
  why: string;
}

export interface LineMeasure {
  /** Along the ground (m), and as the crow flies from its start to its end. */
  length: number;
  straight: number;
  /** Metres climbed and dropped. */
  climb: number;
  drop: number;
  /** The steepest pitch (rise over run, as a share: 0.2 is 20 %) and where it is (world x, z); its sign: + uphill as drawn. */
  steepest: number;
  steepestAt: [number, number];
  /** Each crossing of water deeper than `ford`: its deepest point and how deep (m). */
  fords: { at: [number, number]; depth: number }[];
  /** Metres of it on soft ground, and off the made tracks. */
  soft: number;
  off: number;
  /** Each kind of vehicle's grade of it, lightest first. */
  grades: KindGrade[];
}

/** The line's points (world x, z in CENTIMETRES, in pairs, as a plan board keeps them) every `every` m along it. */
export function resample(pts: readonly number[], every: number): [number, number][] {
  const out: [number, number][] = [];
  if (pts.length < 2) return out;
  out.push([pts[0] / 100, pts[1] / 100]);
  let carry = 0;
  for (let i = 0; i + 3 < pts.length; i += 2) {
    const ax = pts[i] / 100;
    const az = pts[i + 1] / 100;
    const bx = pts[i + 2] / 100;
    const bz = pts[i + 3] / 100;
    const L = len2(bx - ax, bz - az);
    if (L <= 0) continue;
    let d = every - carry;
    while (d <= L) {
      out.push([ax + ((bx - ax) * d) / L, az + ((bz - az) * d) / L]);
      d += every;
    }
    carry = L - (d - every);
  }
  const last: [number, number] = [pts[pts.length - 2] / 100, pts[pts.length - 1] / 100];
  const end = out[out.length - 1];
  if (len2(last[0] - end[0], last[1] - end[1]) > 0.01) out.push(last);
  return out;
}

/** The line measured and graded: the ground as the world's weather has it now (`useWeather`), the kinds' grades in `w`. */
export function measureLine(pts: readonly number[], w?: WeatherState): LineMeasure {
  const M = CONFIG.mapTable.measure;
  const p = resample(pts, M.every);
  const h = p.map(([x, z]) => groundHeight(x, z));
  // Distance along the map to each point.
  const along = new Float64Array(p.length);
  let length = 0;
  let climb = 0;
  let drop = 0;
  let soft = 0;
  let off = 0;
  const fords: { at: [number, number]; depth: number }[] = [];
  let inFord: { at: [number, number]; depth: number } | null = null;
  for (let i = 0; i < p.length; i++) {
    const [x, z] = p[i];
    if (i > 0) {
      const run = len2(x - p[i - 1][0], z - p[i - 1][1]);
      along[i] = along[i - 1] + run;
      const dh = h[i] - h[i - 1];
      length += len2(run, dh);
      if (dh > 0) climb += dh;
      else drop -= dh;
      const mx = (x + p[i - 1][0]) / 2;
      const mz = (z + p[i - 1][1]) / 2;
      if (groundSoftness(mx, mz) > M.soft) soft += run;
      if (surfaceAt(mx, mz) === 0) off += run;
    }
    const d = waterDepth(x, z);
    if (d > M.ford) {
      if (!inFord) fords.push((inFord = { at: [x, z], depth: d }));
      else if (d > inFord.depth) [inFord.at, inFord.depth] = [[x, z], d];
    } else inFord = null;
  }
  // The steepest pitch: each point against the first point at least `pitch` m on (or the end, on a short line).
  let steepest = 0;
  let steepestAt: [number, number] = p[0] ?? [0, 0];
  for (let i = 0, j = 0; i < p.length; i++) {
    if (j < i) j = i;
    while (j < p.length - 1 && along[j] - along[i] < M.pitch) j++;
    const run = along[j] - along[i];
    if (run < Math.min(M.pitch, along[p.length - 1]) * 0.5 || run <= 0) continue;
    const g = (h[j] - h[i]) / run;
    if (Math.abs(g) > Math.abs(steepest)) {
      steepest = g;
      const k = (i + j) >> 1;
      steepestAt = p[k];
    }
  }
  const grades: KindGrade[] = [...POWERED]
    .sort((a, b) => SPECS[a].mass - SPECS[b].mass)
    .map((kind) => {
      const r = gradeLine(goer(kind), p, w);
      return { kind, name: (SPECS[kind] as { name?: string }).name ?? kind, rating: r.rating, why: r.why };
    });
  const a = p[0] ?? [0, 0];
  const b = p[p.length - 1] ?? [0, 0];
  return { length, straight: len2(b[0] - a[0], b[1] - a[1]), climb, drop, steepest, steepestAt, fords, soft, off, grades };
}

/** Metres in words: "640 m", "3.4 km". */
export function metres(m: number): string {
  return m < 1000 ? `${Math.round(m / 10) * 10} m` : `${(m / 1000).toFixed(1)} km`;
}

/** The measure's lines for a card or a panel: what the line is, before the kinds' grades. */
export function measureWords(m: LineMeasure): string[] {
  const fords = m.fords.length ? `${m.fords.length} ford${m.fords.length > 1 ? 's' : ''}, deepest ${m.fords.reduce((a, f) => Math.max(a, f.depth), 0).toFixed(1)} m` : 'no fords';
  return [
    `${metres(m.length)} over the ground (${metres(m.straight)} as the crow flies)`,
    `Climbs ${Math.round(m.climb)} m, drops ${Math.round(m.drop)} m; steepest ${Math.round(Math.abs(m.steepest) * 100)} % ${m.steepest >= 0 ? 'up' : 'down'}`,
    `${fords}; ${metres(m.soft)} soft; ${metres(m.off)} off the tracks`,
  ];
}
