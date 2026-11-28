import { CONFIG } from '../config';
import { REGION } from '../world/region';
import { worksOf } from '../view/truck/works';
import { deckHit, deckTop } from './bridges';
import { severityOf } from './severity';
import { SPECS, specOf, type VehicleSpec } from './specs';
import { groundHeight, softnessAt, surfaceAt } from './terrain';
import { waterDepth } from './water';
import { coverAt, floodNow, useWeather, wetNow, wetSoftness, type WeatherState } from './weather';
import type { TruckState, WorldState } from './world';
import { len2 } from '../core/math';

/**
 * ACCESS RATINGS AND THE RECOVERY PLAN CHECK (the richer-worlds run, W3; CONFIG.access).
 *
 * The owner's principle (RULES.md): every recovery has several possible approaches, and an
 * access rating says how HARD one is, never whether it is allowed. So nothing here forbids
 * anything: it reads the estate as a driver planning a trip would, and grades it.
 *
 * The estate's tracks and trails are a network of points `node` m apart, joined where they
 * meet. For a kind of vehicle at a laden mass in a given weather, each stretch is graded by
 * what it asks of her: soft ground (the ground's softness as the weather has left it, against
 * how firm she needs it: a tank's tracks spread her weight), a climb, water (against her air
 * intake's height: deeper than she can wade is "very hard": a winch across, or a long way round),
 * a bridge (over its limit it strains; far over, it fails under her), and the last stretch off
 * the track to where the wreck lies. The cheapest way there is found (each stretch's length
 * times one plus its grade), and THE ROUTE'S RATING IS ITS WORST STRETCH, with what makes it so.
 *
 * A RECOVERY PLAN for a wreck is a way of getting her home with the trucks the shop sells:
 * driven out once mended (class 1 or 2: mended where she lies), mended with a crane brought to
 * her (class 3: the wrecker goes out, then she drives), towed by another truck, or carried on a
 * deck or the low trailer. Each method's rating is the worst of the trip out and the trip home
 * (laden). A plan is VALID if some method is rated no worse than "very hard": hard work, but a
 * way. The check is run over many estates in the wettest weather a world can have.
 */
export const RATINGS = ['easy', 'fair', 'hard', 'very hard', 'extreme'] as const;
export type Rating = (typeof RATINGS)[number];

/** How a stretch is graded: a number (0 nothing to it) and what makes it so. */
interface Grade {
  pen: number;
  why: string;
}

interface Node {
  x: number;
  z: number;
  /** Neighbours: index and the stretch's length (m). */
  to: [number, number][];
  /** What it is: a built track, a trail's wheel marks, or open ground (beside a bridge, through the river). */
  kind: 'way' | 'trail' | 'off';
}

let NET: Node[] | null = null;
/** The network of the estate's tracks and trails (built once). */
function network(): Node[] {
  if (NET) return NET;
  const A = CONFIG.access;
  const nodes: Node[] = [];
  const grid = new Map<string, number[]>();
  const cellKey = (x: number, z: number) => `${Math.floor(x / 20)},${Math.floor(z / 20)}`;
  const add = (x: number, z: number, kind: Node['kind']): number => {
    nodes.push({ x, z, to: [], kind });
    const k = cellKey(x, z);
    (grid.get(k) ?? grid.set(k, []).get(k)!).push(nodes.length - 1);
    return nodes.length - 1;
  };
  const join = (a: number, b: number): void => {
    const d = len2(nodes[a].x - nodes[b].x, nodes[a].z - nodes[b].z);
    nodes[a].to.push([b, d]);
    nodes[b].to.push([a, d]);
  };
  const lines: { pts: [number, number][]; trail: boolean }[] = [...(REGION.ways ?? []).map((pts) => ({ pts, trail: false })), ...(REGION.trails ?? []).map((t) => ({ pts: t.pts, trail: true })), ...(REGION.oldFords ?? []).map((pts) => ({ pts, trail: true })), ...(REGION.oldRoads ?? []).map((pts) => ({ pts, trail: true }))];
  for (const { pts, trail } of lines) {
    let last = -1;
    let since = Infinity;
    for (let i = 0; i < pts.length; i++) {
      const [x, z] = pts[i];
      if (last >= 0) since = len2(x - nodes[last].x, z - nodes[last].z);
      if (since < A.node && i < pts.length - 1) continue;
      const n = add(x, z, trail ? 'trail' : 'way');
      if (last >= 0) join(last, n);
      last = n;
      since = 0;
    }
  }
  // Where lines meet: points of different lines within `meet` m are joined.
  for (let i = 0; i < nodes.length; i++) {
    const n = nodes[i];
    const cx = Math.floor(n.x / 20);
    const cz = Math.floor(n.z / 20);
    for (let dx = -1; dx <= 1; dx++)
      for (let dz = -1; dz <= 1; dz++)
        for (const j of grid.get(`${cx + dx},${cz + dz}`) ?? []) {
          if (j <= i || n.to.some(([k]) => k === j)) continue;
          if (len2(nodes[j].x - n.x, nodes[j].z - n.z) < A.meet) join(i, j);
        }
  }
  NET = nodes;
  return nodes;
}

/** What a vehicle is, for the grading: her laden mass (kg), how deep she can wade (m), how firm she needs the ground. */
export interface Goer {
  kind: string;
  mass: number;
  wade: number;
  firm: number;
  /** The climb she takes in her stride, and how hard each unit of climb beyond it is. */
  easy: number;
  climb: number;
}

/** A kind of vehicle as the grading sees her, carrying `extra` kg. */
export function goer(kind: string, extra = 0): Goer {
  const T: VehicleSpec = SPECS[kind];
  const A = CONFIG.access;
  return { kind, mass: T.mass + extra, wade: worksOf(kind).engine.intake[1] * A.wadeShare, firm: T.track ? A.firmTracks : A.firmWheels, easy: T.track ? A.easyTracks : A.easyGrade, climb: T.track ? A.gradeTracks : A.grade };
}

/** One stretch from (ax, az) to (bx, bz) graded for her (the weather as `useWeather` has it). */
function grade(g: Goer, ax: number, az: number, bx: number, bz: number, wet: { open: number; forest: number }, off: boolean): Grade {
  const A = CONFIG.access;
  const mx = (ax + bx) / 2;
  const mz = (az + bz) / 2;
  const len = len2(bx - ax, bz - az) || 1;
  let best: Grade = { pen: off ? A.offTrack : 0, why: off ? 'off the track' : '' };
  const worse = (pen: number, why: string): void => {
    if (pen > best.pen) best = { pen, why };
  };
  // A bridge under her?
  const deck = deckTop(mx, mz);
  const bridge = deck > -Infinity ? deckHit.bridge : null;
  if (bridge) {
    const over = g.mass / (bridge.limit * 1000);
    if (over > CONFIG.made.bridges.snap) worse(A.collapse, `the ${bridge.limit} t bridge would fail under her`);
    else if (over > 1) worse(A.strain * (over - 1) * 10, `over the ${bridge.limit} t bridge's limit`);
    return best;
  }
  // The ground as the weather has left it.
  const k = coverAt(mx, mz);
  const s = wetSoftness(softnessAt(mx, mz), wet.open + (wet.forest - wet.open) * k, surfaceAt(mx, mz));
  worse(Math.max(0, s - g.firm) * A.mud, 'soft ground');
  // The climb.
  const rise = Math.abs(groundHeight(bx, bz) - groundHeight(ax, az)) / len;
  worse(Math.max(0, rise - g.easy) * g.climb * (s > 0.4 ? 2 : 1), 'steep');
  // Water.
  const d = Math.max(waterDepth(ax, az), waterDepth(mx, mz), waterDepth(bx, bz));
  if (d > g.wade) worse(A.drown + (d - g.wade) * A.drown, 'water deeper than she can wade');
  else if (d > 0.05) worse((A.wade * d) / g.wade, 'water to wade');
  return best;
}

/** A route graded: its rating, the worst stretch's grade and what makes it so, and its length. */
export interface Route {
  rating: Rating;
  pen: number;
  why: string;
  length: number;
}

export const ratingOf = (pen: number): Rating => {
  const R = CONFIG.access.ratings;
  return pen < R[0] ? 'easy' : pen < R[1] ? 'fair' : pen < R[2] ? 'hard' : pen < R[3] ? 'very hard' : 'extreme';
};

/** The nearest network point to (x, z). */
function nearest(x: number, z: number): number {
  const N = network();
  let best = 0;
  let bd = Infinity;
  for (let i = 0; i < N.length; i++) {
    const d = (N[i].x - x) ** 2 + (N[i].z - z) ** 2;
    if (d < bd) [bd, best] = [d, i];
  }
  return best;
}

/**
 * The easiest route for `g` from the yard to (x, z) (the same way back), in the weather `w`
 * (none: as it is now in the world the caller has `useWeather`d, or as designed).
 */
export function routeTo(g: Goer, x: number, z: number, w?: WeatherState): Route {
  const A = CONFIG.access;
  const N = network();
  // (The water's depths are read in this weather; the world's own is put back after.)
  const was = { ...wetNow(), flood: floodNow() };
  if (w) useWeather(w);
  const wet = { open: w?.open ?? CONFIG.weather.ground.normal, forest: w?.forest ?? CONFIG.weather.ground.normal };
  const from = nearest(REGION.start.x, REGION.start.z);
  // Dijkstra over the whole network: cost is length x (1 + grade); a route's rating is its worst stretch.
  const cost = new Float64Array(N.length).fill(Infinity);
  const worst = new Float64Array(N.length);
  const why: string[] = new Array(N.length).fill('');
  const done = new Uint8Array(N.length);
  cost[from] = 0;
  const open: number[] = [from];
  while (open.length) {
    let bi = 0;
    for (let i = 1; i < open.length; i++) if (cost[open[i]] < cost[open[bi]]) bi = i;
    const u = open[bi];
    open[bi] = open[open.length - 1];
    open.pop();
    if (done[u]) continue;
    done[u] = 1;
    for (const [v, len] of N[u].to) {
      if (done[v]) continue;
      const gr = grade(g, N[u].x, N[u].z, N[v].x, N[v].z, wet, N[u].kind === 'off' || N[v].kind === 'off');
      const trail = N[u].kind === 'trail' || N[v].kind === 'trail' ? A.trail : 0;
      const pen = Math.max(gr.pen, trail);
      const c = cost[u] + len * (1 + pen);
      if (c < cost[v]) {
        cost[v] = c;
        worst[v] = Math.max(worst[u], pen);
        why[v] = pen >= worst[u] ? (gr.pen >= trail ? gr.why : 'a rough trail') : why[u];
        open.push(v);
      }
    }
  }
  // The last stretch, off the track to her: from whichever of the nearest `approaches` points
  // of the network gives the easiest way in (a driver comes at her from the gentlest side).
  const near: number[] = [];
  for (let i = 0; i < N.length; i++) if (Number.isFinite(cost[i]) && N[i].kind !== 'off') near.push(i);
  near.sort((p, q) => (N[p].x - x) ** 2 + (N[p].z - z) ** 2 - ((N[q].x - x) ** 2 + (N[q].z - z) ** 2));
  let best: { pen: number; why: string; len: number } | null = null;
  for (const to of near.slice(0, A.approaches)) {
    let pen = worst[to];
    let w2 = why[to];
    let len = cost[to];
    const n = N[to];
    const off = len2(x - n.x, z - n.z);
    const steps = Math.max(1, Math.ceil(off / A.node));
    for (let i = 0; i < steps && off > A.onTrack; i++) {
      const ax = n.x + ((x - n.x) * i) / steps;
      const az = n.z + ((z - n.z) * i) / steps;
      const bx = n.x + ((x - n.x) * (i + 1)) / steps;
      const bz = n.z + ((z - n.z) * (i + 1)) / steps;
      const gr = grade(g, ax, az, bx, bz, wet, true);
      len += (off / steps) * (1 + gr.pen);
      if (gr.pen > pen) [pen, w2] = [gr.pen, gr.why];
    }
    // Or WINCHED to the track (or let down to it) by a truck standing there, if she lies within
    // a winch cable's reach: hard work, harder the steeper the pull, but no driving on it.
    if (off <= A.winchReach) {
      const slope = Math.abs(groundHeight(x, z) - groundHeight(n.x, n.z)) / Math.max(1, off);
      const wp = Math.max(worst[to], A.winch + slope * A.winchGrade);
      if (wp < pen) [pen, w2, len] = [wp, 'winched to the track', cost[to] + off * (1 + A.winch)];
    }
    if (!best || pen < best.pen - 1e-6 || (Math.abs(pen - best.pen) < 1e-6 && len < best.len)) best = { pen, why: w2, len };
  }
  // Where that is still worse than hard (a wreck far out on rough ground, a cliff on the straight
  // line): CROSS-COUNTRY, the easiest way over the open ground on a grid round her to wherever
  // it meets the network, as a driver picking a line across the hill would.
  if (!best || best.pen >= A.ratings[2]) {
    const cc = crossCountry(g, x, z, wet);
    for (let i = 0; i < N.length; i++) {
      if (!Number.isFinite(cost[i]) || N[i].kind === 'off') continue;
      const k = cc.at(N[i].x, N[i].z);
      if (k < 0 || !Number.isFinite(cc.cost[k])) continue;
      const pen = Math.max(worst[i], cc.worst[k]);
      const len = cost[i] + cc.cost[k];
      if (!best || pen < best.pen - 1e-6 || (Math.abs(pen - best.pen) < 1e-6 && len < best.len)) best = { pen, why: cc.worst[k] > worst[i] ? cc.why[k] : why[i], len };
    }
  }
  const { pen, why: w2, len } = best ?? { pen: Infinity, why: 'no way there', len: Infinity };
  if (w) useWeather({ ...was } as WeatherState);
  return { rating: ratingOf(pen), pen, why: w2 || 'nothing much', length: len };
}

/**
 * A line drawn on the map table graded for her, as it is drawn (docs/REAL_PLACES_PLAN.md R3;
 * sim/routeMeasure.ts): each stretch between its points (world x, z) as `grade` has it, off the
 * track wherever the ground under its middle is no made way. Its rating is its worst stretch, as a
 * route's is. In the weather `w` (none: as the world has it now).
 */
export function gradeLine(g: Goer, pts: readonly [number, number][], w?: WeatherState): Route {
  const was = { ...wetNow(), flood: floodNow() };
  if (w) useWeather(w);
  const wet = { open: w?.open ?? CONFIG.weather.ground.normal, forest: w?.forest ?? CONFIG.weather.ground.normal };
  let pen = 0;
  let why = '';
  let length = 0;
  for (let i = 0; i + 1 < pts.length; i++) {
    const [ax, az] = pts[i];
    const [bx, bz] = pts[i + 1];
    const gr = grade(g, ax, az, bx, bz, wet, surfaceAt((ax + bx) / 2, (az + bz) / 2) === 0);
    length += len2(bx - ax, bz - az);
    if (gr.pen > pen) [pen, why] = [gr.pen, gr.why];
  }
  if (w) useWeather({ ...was } as WeatherState);
  return { rating: ratingOf(pen), pen, why: why || 'nothing much', length };
}

/**
 * The open ground round (x, z) on a grid (`cross.step` m, out to `cross.radius` m), each cell
 * reached from her by the easiest way over it (Dijkstra: cost is length x (1 + grade)), with
 * the worst stretch on the way and what makes it so.
 */
function crossCountry(g: Goer, x: number, z: number, wet: { open: number; forest: number }): { cost: Float64Array; worst: Float64Array; why: string[]; at: (px: number, pz: number) => number } {
  const C = CONFIG.access.cross;
  const n = Math.round(C.radius / C.step) * 2 + 1;
  const half = (n - 1) / 2;
  const cx = (i: number) => x + ((i % n) - half) * C.step;
  const cz = (i: number) => z + (Math.floor(i / n) - half) * C.step;
  const cost = new Float64Array(n * n).fill(Infinity);
  const worst = new Float64Array(n * n);
  const why: string[] = new Array(n * n).fill('');
  const done = new Uint8Array(n * n);
  const start = half * n + half;
  cost[start] = 0;
  // (A binary heap of [cost, cell].)
  const heap: [number, number][] = [[0, start]];
  const push = (c: number, i: number): void => {
    heap.push([c, i]);
    let k = heap.length - 1;
    while (k > 0) {
      const p = (k - 1) >> 1;
      if (heap[p][0] <= heap[k][0]) break;
      [heap[p], heap[k]] = [heap[k], heap[p]];
      k = p;
    }
  };
  const pop = (): [number, number] => {
    const top = heap[0];
    const last = heap.pop()!;
    if (heap.length) {
      heap[0] = last;
      let k = 0;
      for (;;) {
        const l = 2 * k + 1;
        const r = l + 1;
        let m = k;
        if (l < heap.length && heap[l][0] < heap[m][0]) m = l;
        if (r < heap.length && heap[r][0] < heap[m][0]) m = r;
        if (m === k) break;
        [heap[m], heap[k]] = [heap[k], heap[m]];
        k = m;
      }
    }
    return top;
  };
  while (heap.length) {
    const [, u] = pop();
    if (done[u]) continue;
    done[u] = 1;
    const ux = u % n;
    const uz = Math.floor(u / n);
    for (let dz = -1; dz <= 1; dz++)
      for (let dx = -1; dx <= 1; dx++) {
        if (!dx && !dz) continue;
        const vx = ux + dx;
        const vz = uz + dz;
        if (vx < 0 || vz < 0 || vx >= n || vz >= n) continue;
        const v = vz * n + vx;
        if (done[v]) continue;
        const gr = grade(g, cx(u), cz(u), cx(v), cz(v), wet, true);
        const c = cost[u] + C.step * len2(dx, dz) * (1 + gr.pen);
        if (c < cost[v]) {
          cost[v] = c;
          worst[v] = Math.max(worst[u], gr.pen);
          why[v] = gr.pen >= worst[u] ? gr.why : why[u];
          push(c, v);
        }
      }
  }
  const at = (px: number, pz: number): number => {
    const i = Math.round((px - x) / C.step) + half;
    const j = Math.round((pz - z) / C.step) + half;
    return i < 0 || j < 0 || i >= n || j >= n ? -1 : j * n + i;
  };
  return { cost, worst, why, at };
}

/** A way to get a wreck home, and how hard it is. */
export interface Method {
  how: 'drive' | 'crane' | 'tow' | 'carry' | 'trailer';
  /** The truck that goes out for her (her own kind for `drive`). */
  by: string;
  rating: Rating;
  pen: number;
  why: string;
}

/** The kinds that can go out under their own power (not a trailer). */
const drivers = (): string[] => Object.keys(SPECS).filter((k) => !SPECS[k].trailer);

/** Every way to get the truck `t` home, easiest first, in the weather `w` (default: the world's now). */
/** (`cls`: the class to plan for: the scouts' report, say; else what she truly is.) */
export function recoveryPlan(t: TruckState, w?: WeatherState, cls = severityOf(t)): Method[] {
  const her = specOf(t);
  const x = t.pos[0];
  const z = t.pos[2];
  const out: Method[] = [];
  const both = (by: string, outbound: Route, back: Route, how: Method['how']): void => {
    const worse = outbound.pen >= back.pen ? outbound : back;
    out.push({ how, by, rating: worse.rating, pen: worse.pen, why: worse.why });
  };
  const there: Record<string, Route> = {};
  const reach = (kind: string): Route => (there[kind] ??= routeTo(goer(kind), x, z, w));
  // Mended where she lies and driven home (her own trip back is the route, in her own kind).
  if (cls <= 2) both(t.spec, reach(t.spec), reach(t.spec), 'drive');
  // A crane brought to her (the Drover), then she drives.
  if (cls === 3) for (const k of drivers().filter((k) => SPECS[k].crane)) both(k, reach(k), reach(t.spec), 'crane');
  for (const k of drivers()) {
    if (k === t.spec) continue;
    // Towed home behind another truck (the bridges bear them one at a time: the heavier counts).
    const tower = SPECS[k];
    const heavier = tower.mass >= her.mass ? goer(k) : goer(t.spec);
    if (tower.mass >= her.mass * CONFIG.access.towShare) both(k, reach(k), routeTo(heavier, x, z, w), 'tow');
    // Carried on her deck.
    if (tower.deck && tower.deck.capacity >= her.mass) both(k, reach(k), routeTo(goer(k, her.mass), x, z, w), 'carry');
  }
  // On the low trailer behind any truck strong enough to pull it (tractor, trailer and wreck together).
  for (const tr of Object.keys(SPECS).filter((k) => SPECS[k].trailer && SPECS[k].deck && SPECS[k].deck!.capacity >= her.mass)) {
    for (const k of drivers()) {
      if (SPECS[k].mass < (SPECS[tr].mass + her.mass) * CONFIG.access.pullShare) continue;
      both(k, routeTo(goer(k, SPECS[tr].mass), x, z, w), routeTo(goer(k, SPECS[tr].mass + her.mass), x, z, w), 'trailer');
    }
  }
  // (Easiest first; among ways rated alike, the lighter truck: you would not send a tank where a Ranger will do.)
  return out.sort((a, b) => RATINGS.indexOf(a.rating) - RATINGS.indexOf(b.rating) || SPECS[a.by].mass - SPECS[b.by].mass || a.pen - b.pen);
}

/** Is there a way home for her no worse than "very hard"? */
export const planValid = (plan: Method[]): boolean => plan.some((m) => RATINGS.indexOf(m.rating) <= RATINGS.indexOf('very hard'));

/** The wettest weather a world can have: waterlogged everywhere, the burns in full spate. */
export function wettest(): WeatherState {
  return { difficulty: 'wet', hours: 0, rng: 1, spells: [{ kind: 'heavy', from: 0, to: 1e9 }], open: 1, forest: 1, flood: 1 };
}

/**
 * A line for the board and the radio. It never gives away what is wrong with her (that is the
 * scouts' to find): before a report, only how hard she is to REACH (the best of the trucks
 * there are); once reported, how hard the best way HOME is for the class reported. In the
 * weather as it is now. Worked out again only when her place, the weather (a little), or
 * her report changes.
 */
export function accessLine(s: WorldState, t: TruckState): string {
  const cls = s.reports?.[t.id] ?? 0;
  const w = s.weather;
  const key = `${cls}|${Math.round((w?.open ?? 0) * 20)}|${Math.round((w?.forest ?? 0) * 20)}|${Math.round((w?.flood ?? 0) * 10)}|${Math.round(t.pos[0] / 5)}|${Math.round(t.pos[2] / 5)}`;
  const had = lines.get(t.id);
  if (had && had.key === key) return had.line;
  // (At most one worked out each `lineGap` s, so opening the card never stalls a frame: the last line meanwhile.)
  const now = typeof performance !== 'undefined' ? performance.now() : 0;
  if (now - lastWork < CONFIG.access.lineGap * 1000) return had?.line ?? '…';
  lastWork = now;
  let line: string;
  if (!cls) {
    let best: (Route & { by: string }) | null = null;
    for (const k of drivers()) {
      const r = routeTo(goer(k), t.pos[0], t.pos[2], w);
      if (!best || r.pen < best.pen) best = { ...r, by: k };
    }
    line = best ? `To reach her: ${best.rating} (${best.why})` : '';
  } else {
    const m = recoveryPlan(t, w, cls)[0];
    const name = m ? ((SPECS[m.by] as { name?: string }).name ?? m.by) : '';
    const how = m ? { drive: 'mended and driven out', crane: `a crane (the ${name}) to her`, tow: `towed by the ${name}`, carry: `carried on the ${name}`, trailer: `on the low trailer behind the ${name}` }[m.how] : '';
    line = m ? `Home: ${m.rating} (${m.why}); easiest ${how}` : '';
  }
  lines.set(t.id, { key, line });
  return line;
}
const lines = new Map<string, { key: string; line: string }>();
let lastWork = -Infinity;
