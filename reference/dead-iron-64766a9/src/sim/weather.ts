import { CONFIG } from '../config';
import { clamp } from '../core/math';
import { REGION } from '../world/region';
import { softnessAt, surfaceAt } from './terrain';

/**
 * WEATHER AND WET GROUND (run 3, piece W1; CONFIG.weather).
 *
 * What is modelled: rain falls on the whole estate alike (it is 3 km across: one shower covers
 * it), so the ground's wetness differs from place to place only by what lies over it. Two
 * numbers are kept, open ground's and the forest floor's; a point's wetness is the two blended
 * by its tree cover. Under the trees less rain reaches the ground (the canopy catches some)
 * and it dries far more slowly (shade, no wind). Each game hour:
 *
 *     wet += rain * soak * catch * (1 - wet)          (rain fills what is left to fill)
 *     wet -= dry * (wet - driest) * (1 - cloud / 2)    (drying, slower under a grey sky)
 *
 * The estate's softness map is the ground as designed, at `ground.normal`; wetter than that,
 * soft ground grows softer toward bog (softest first), drier it firms. Gravel takes little of
 * it and tarmac none. The burns and tarns run higher with the rain (`flood`: a spate that
 * climbs while it rains hard and falls back after), so fords deepen.
 *
 * The weather is dealt ahead as a run of spells from a random number kept in the state, so a
 * joined player's forecast is the host's, and the forecast is true. All of it is in
 * `WorldState.weather`: plain numbers, sent with each snapshot. A world without it (the tests)
 * is at `normal` with no spate: exactly the ground as it was before the weather came in.
 */
export type WeatherKind = keyof typeof CONFIG.weather.kinds;
export type Difficulty = keyof typeof CONFIG.weather.difficulty;
export const WEATHER_KINDS = Object.keys(CONFIG.weather.kinds) as WeatherKind[];
export const DIFFICULTIES = Object.keys(CONFIG.weather.difficulty) as Difficulty[];
export const isDifficulty = (d: unknown): d is Difficulty => typeof d === 'string' && (DIFFICULTIES as string[]).includes(d);

export interface Spell {
  kind: WeatherKind;
  /** When it starts and ends, in game hours since the game began. */
  from: number;
  to: number;
}

export interface WeatherState {
  difficulty: Difficulty;
  /** Game hours since the weather began. */
  hours: number;
  /** The random generator's state (mulberry32), for the spells still to be dealt. */
  rng: number;
  /** The spells from now on (the first is the one now), dealt `forecast` + a spell ahead. */
  spells: Spell[];
  /** Wetness, 0 bone dry .. 1 waterlogged: open ground, and under the trees. */
  open: number;
  forest: number;
  /** How far up the burns and tarns are, 0 (as designed) .. 1 (full spate). */
  flood: number;
}

/** The weather as it lies over everything at this moment (what the model and the drawing read). */
export interface WeatherNow {
  kind: WeatherKind;
  /** Rain falling now 0..1 (a shower's bursts included), cloud 0..1, fog 0..1. */
  rain: number;
  cloud: number;
  fog: number;
  open: number;
  forest: number;
  flood: number;
}

const W = CONFIG.weather;

/** One step of mulberry32 on a state; returns the next state and a number in 0..1. */
function next(s: number): [number, number] {
  const t0 = (s + 0x6d2b79f5) | 0;
  let t = Math.imul(t0 ^ (t0 >>> 15), 1 | t0);
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
  return [t0, ((t ^ (t >>> 14)) >>> 0) / 4294967296];
}

/** Deals spells onto the end of the list until it reaches `until` game hours. */
function deal(w: WeatherState, until: number): void {
  while (!w.spells.length || w.spells[w.spells.length - 1].to < until) {
    const last = w.spells[w.spells.length - 1];
    const weights = W.difficulty[w.difficulty] as unknown as Record<WeatherKind, number>;
    // (Never the same kind twice running: a spell's end is a change.)
    const kinds = WEATHER_KINDS.filter((k) => k !== last?.kind);
    const sum = kinds.reduce((a, k) => a + weights[k], 0);
    let r: number;
    [w.rng, r] = next(w.rng);
    let kind = kinds[kinds.length - 1];
    for (const k of kinds) {
      if ((r -= weights[k] / sum) <= 0) {
        kind = k;
        break;
      }
    }
    const [lo, hi] = W.kinds[kind].hours;
    [w.rng, r] = next(w.rng);
    const from = last?.to ?? w.hours;
    w.spells.push({ kind, from, to: from + lo + (hi - lo) * r });
  }
}

/** The weather for a new game: from a seed (the estate's), the first spell dry unless `first` says otherwise. */
export function newWeather(seed: number, difficulty: Difficulty = W.start as Difficulty, first?: WeatherKind): WeatherState {
  const w: WeatherState = { difficulty, hours: 0, rng: (seed * 2654435761) | 0, spells: [], open: W.ground.normal, forest: W.ground.normal, flood: 0 };
  // (A game opens in a dry spell, so the first trip out can be made before the rain: the forecast says when it comes.)
  const [lo, hi] = W.kinds[first ?? 'dry'].hours;
  let r: number;
  [w.rng, r] = next(w.rng);
  w.spells.push({ kind: first ?? 'dry', from: 0, to: lo + (hi - lo) * r });
  deal(w, W.forecast + 1);
  return w;
}

/** The rain falling at game hour `h` in a spell of this kind (a shower's bursts: on for `burst` of each `period`). */
function rainIn(kind: WeatherKind, h: number): number {
  const k = W.kinds[kind] as { rain: number; burst?: number; period?: number };
  if (!k.burst || !k.period) return k.rain;
  const phase = (h / k.period) % 1;
  // (Soft edges: a shower comes on and goes off over a tenth of its period.)
  const edge = 0.1;
  const on = clamp(Math.min(phase, k.burst - phase) / edge + 0.5, 0, 1);
  return k.rain * on;
}

/** The spell at game hour h (the last dealt if past them all). */
const spellAt = (w: WeatherState, h: number): Spell => w.spells.find((s) => h < s.to) ?? w.spells[w.spells.length - 1];

/** What the weather is at this moment: the spell's, blended into the next over its last half hour (so the sky greys before the rain). */
export function weatherNow(w: WeatherState | undefined): WeatherNow {
  if (!w) return { kind: 'dry', rain: 0, cloud: 0, fog: 0, open: W.ground.normal, forest: W.ground.normal, flood: 0 };
  const s = spellAt(w, w.hours);
  const after = w.spells[w.spells.indexOf(s) + 1];
  const blend = after ? clamp(1 - (s.to - w.hours) / 0.5, 0, 1) : 0;
  const a = W.kinds[s.kind];
  const b = after ? W.kinds[after.kind] : a;
  const mix = (x: number, y: number) => x + (y - x) * blend;
  return {
    kind: s.kind,
    rain: mix(rainIn(s.kind, w.hours), after ? rainIn(after.kind, w.hours) : 0),
    cloud: mix(a.cloud, b.cloud),
    fog: mix(a.fog, b.fog),
    open: w.open,
    forest: w.forest,
    flood: w.flood,
  };
}

/** Steps the weather and the ground's wetness on by `dh` game hours. */
export function stepWeather(w: WeatherState, dh: number): void {
  if (dh <= 0) return;
  const G = W.ground;
  const now = weatherNow(w);
  const drying = 1 - now.cloud / 2;
  w.open += (now.rain * G.soak * (1 - w.open) - G.dryOpen * drying * (w.open - G.dry)) * dh;
  w.forest += (now.rain * G.soak * G.catch * (1 - w.forest) - G.dryForest * drying * (w.forest - G.dry)) * dh;
  w.open = clamp(w.open, G.dry, 1);
  w.forest = clamp(w.forest, G.dry, 1);
  // The spate: climbs with hard rain (the burns gather the whole hill's), falls back by a share of itself.
  w.flood = clamp(w.flood + (now.rain * now.rain * W.flood.fill * (1 - w.flood) - W.flood.fall * w.flood) * dh, 0, 1);
  w.hours += dh;
  while (w.spells.length > 1 && w.spells[0].to <= w.hours) w.spells.shift();
  deal(w, w.hours + W.forecast + 1);
}

/**
 * The forecast at the yard: the spells in the next `forecast` hours, as the clock's hours
 * they start at. True: these are the spells that will come.
 */
export function forecast(w: WeatherState | undefined, clock: number): { kind: WeatherKind; label: string; at: number; hours: number; now: boolean }[] {
  if (!w) return [];
  return w.spells
    .filter((s) => s.from < w.hours + W.forecast)
    .map((s, i) => ({ kind: s.kind, label: W.kinds[s.kind].label, at: (((clock + Math.max(0, s.from - w.hours)) % 24) + 24) % 24, hours: s.to - Math.max(s.from, w.hours), now: i === 0 }));
}

// ---- What the ground and the water read: the weather as it now lies, set by `useWeather` ----

/** The wetness and spate now (set each tick by the simulation, and each frame by a joined player's app from the snapshot). */
const NOW: { open: number; forest: number; flood: number } = { open: W.ground.normal, forest: W.ground.normal, flood: 0 };

/** Takes the world's weather as what the ground and the water read until the next call. */
export function useWeather(w: WeatherState | undefined): void {
  NOW.open = w?.open ?? W.ground.normal;
  NOW.forest = w?.forest ?? W.ground.normal;
  NOW.flood = w?.flood ?? 0;
}

/** The spate now (0..1): sim/water.ts raises the burns and tarns by it. */
export const floodNow = (): number => NOW.flood;
/** The wetness now, open and under the trees. */
export const wetNow = (): { open: number; forest: number } => ({ open: NOW.open, forest: NOW.forest });

// Tree cover, 0..1, on a coarse grid (trees counted per cell): what blends the two wetnesses.
const CC = W.cover.cell;
const CNX = Math.ceil(REGION.sizeX / CC) + 1;
const CNZ = Math.ceil(REGION.sizeZ / CC) + 1;
let coverGrid: Float32Array | null = null;
/** The cover grid (built once): `CNX` x `CNZ` cells `cell` m a side from the field's north-west corner. */
export function coverMap(): { grid: Float32Array; nx: number; nz: number; cell: number } {
  if (!coverGrid) {
    const count = new Float32Array(CNX * CNZ);
    for (const [x, z] of REGION.trees) {
      const c = Math.floor((x + REGION.sizeX / 2) / CC);
      const r = Math.floor((z + REGION.sizeZ / 2) / CC);
      if (c >= 0 && r >= 0 && c < CNX && r < CNZ) count[r * CNX + c]++;
    }
    coverGrid = count.map((n) => Math.min(1, n / W.cover.full));
  }
  return { grid: coverGrid, nx: CNX, nz: CNZ, cell: CC };
}

/** How much of the ground at (x, z) is under trees, 0..1 (blended between the cells' middles). */
export function coverAt(x: number, z: number): number {
  const { grid } = coverMap();
  const fc = clamp((x + REGION.sizeX / 2) / CC - 0.5, 0, CNX - 1.0001);
  const fr = clamp((z + REGION.sizeZ / 2) / CC - 0.5, 0, CNZ - 1.0001);
  const c = Math.floor(fc);
  const r = Math.floor(fr);
  const u = fc - c;
  const v = fr - r;
  const i = r * CNX + c;
  const c1 = Math.min(c + 1, CNX - 1) - c;
  const r1 = (Math.min(r + 1, CNZ - 1) - r) * CNX;
  return (grid[i] * (1 - u) + grid[i + c1] * u) * (1 - v) + (grid[i + r1] * (1 - u) + grid[i + r1 + c1] * u) * v;
}

/** The wetness of the ground at (x, z) now. */
export const wetAt = (x: number, z: number): number => {
  const k = coverAt(x, z);
  return NOW.open + (NOW.forest - NOW.open) * k;
};

/**
 * Softness as the weather has left it, from the designed softness `s0`, the wetness `wet` and
 * what the ground is surfaced with: the one rule the wheels, the kit and the drawing share.
 * At `ground.normal` it is `s0` exactly.
 */
export function wetSoftness(s0: number, wet: number, surface: number): number {
  const S = W.soften;
  const take = S.surface[surface] ?? 1;
  const e = wet - W.ground.normal;
  if (e >= 0) {
    // (Wetter: a share of the way to bog, more of it for ground already soft.)
    const span = 1 - W.ground.normal;
    return s0 + (1 - s0) * S.rise * (e / span) * take * (1 - S.softFirst + S.softFirst * s0);
  }
  return s0 * Math.max(0, 1 + S.firm * e * take);
}

/** The ground's softness at (x, z) as the weather has left it: what the wheels read. */
export function groundSoftness(x: number, z: number): number {
  const s0 = softnessAt(x, z);
  if (NOW.open === W.ground.normal && NOW.forest === W.ground.normal) return s0;
  return wetSoftness(s0, wetAt(x, z), surfaceAt(x, z));
}

/** The ground's state in words, for the forecast: from open ground's wetness. */
export function groundWords(wet: number): string {
  const n = W.ground.normal;
  return wet < n - 0.15 ? 'dry and firm' : wet < n + 0.1 ? 'as usual' : wet < n + 0.3 ? 'wet' : wet < n + 0.5 ? 'very wet' : 'waterlogged';
}

/** The burns in words, from the spate. */
export const floodWords = (flood: number): string => (flood < 0.1 ? 'normal' : flood < 0.35 ? 'up a little' : flood < 0.65 ? 'high' : 'in spate');

/** The forecast as the yard's card shows it (lines, and a one-line summary). */
export function forecastCard(w: WeatherState | undefined, clock: number): { lines: { text: string; note: string }[]; summary: string } {
  if (!w) return { lines: [], summary: '' };
  const hhmm = (h: number) => `${String(Math.floor(h)).padStart(2, '0')}:${String(Math.floor((h % 1) * 60)).padStart(2, '0')}`;
  const f = forecast(w, clock);
  const lines = f.map((s) => ({
    text: s.now ? `Now: ${s.label}` : `${hhmm(s.at)}  ${s.label}`,
    note: s.now ? `Ground ${groundWords(w.open)}; in the woods ${groundWords(w.forest)}; burns ${floodWords(w.flood)}` : `for about ${Math.max(1, Math.round(s.hours))} hour${Math.round(s.hours) > 1 ? 's' : ''}`,
  }));
  const wet = f.find((s) => !s.now && W.kinds[s.kind].rain > 0);
  const nowRain = W.kinds[f[0]?.kind ?? 'dry'].rain > 0;
  const summary = `${f[0] ? `Now ${f[0].label}` : ''}${wet && !nowRain ? `; ${wet.label} from ${hhmm(wet.at)}` : ''}. Ground ${groundWords(w.open)}.`;
  return { lines: lines.slice(0, 7), summary };
}
