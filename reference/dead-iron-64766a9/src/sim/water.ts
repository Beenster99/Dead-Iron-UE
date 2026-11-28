import { groundHeight } from './terrain';
import { REGION } from '../world/region';
import { CONFIG } from '../config';
import { floodNow } from './weather';
import { len2 } from '../core/math';

/**
 * WATER (W2): where it is, how high its surface stands, how deep it is and which way it runs.
 * The burns are each a ribbon `width` m either side of their line, their surface the height
 * the place gives (a made estate: its water over its bed, `Region.streams[].surface`), else
 * a little above the ground at the line; the tarns are flat and round. In spate (sim/weather.ts)
 * all of it stands higher and the burns spread where their banks are low.
 *
 * The vehicle model reads it (sim/vehicle.ts: her body's buoyancy and the water's drag and
 * current on her; her engine's air intake), and so do the splash and the wash's sound.
 * `waterAt` is the one question for anything that floats or wades: run 4's amphibians too.
 *
 * Kept in squares `BUCKET` m a side, each listing the stretches of burn and the tarns that
 * reach into it, so asking is a few short sums however much water the place has.
 */
const BUCKET = 25;
/** How far a burn's surface stands above the ground at its line where the place gives no surface (m). */
export const BURN_SURFACE = 0.22;

interface Reach {
  ax: number;
  az: number;
  bx: number;
  bz: number;
  /** Half the ribbon's width (m), and the surface's height at each end. */
  half: number;
  ay: number;
  by: number;
  /** The current at its middle as designed (m/s), and which way along it (+1 from a to b, -1 from b to a). */
  current: number;
  down: number;
}
interface Pool {
  x: number;
  z: number;
  r: number;
  y: number;
}

const EMPTY: { reaches: Reach[]; pools: Pool[] } = { reaches: [], pools: [] };
let buckets: Map<number, { reaches: Reach[]; pools: Pool[] }> | null = null;
const key = (i: number, j: number): number => i * 100003 + j;

function build(): Map<number, { reaches: Reach[]; pools: Pool[] }> {
  const map = new Map<number, { reaches: Reach[]; pools: Pool[] }>();
  const at = (i: number, j: number) => {
    let b = map.get(key(i, j));
    if (!b) map.set(key(i, j), (b = { reaches: [], pools: [] }));
    return b;
  };
  const cover = (x0: number, z0: number, x1: number, z1: number, add: (b: { reaches: Reach[]; pools: Pool[] }) => void): void => {
    for (let i = Math.floor(x0 / BUCKET); i <= Math.floor(x1 / BUCKET); i++) for (let j = Math.floor(z0 / BUCKET); j <= Math.floor(z1 / BUCKET); j++) add(at(i, j));
  };
  for (const s of REGION.streams) {
    const level = (k: number): number => s.surface?.[k] ?? groundHeight(s.pts[k][0], s.pts[k][1]) + BURN_SURFACE;
    // (Downstream: toward the lower end.)
    const down = level(0) >= level(s.pts.length - 1) ? 1 : -1;
    for (let k = 0; k + 1 < s.pts.length; k++) {
      const [ax, az] = s.pts[k];
      const [bx, bz] = s.pts[k + 1];
      const r: Reach = { ax, az, bx, bz, half: s.width, ay: level(k), by: level(k + 1), current: s.current ?? 0, down };
      const w = s.width + CONFIG.weather.flood.widen;
      cover(Math.min(ax, bx) - w, Math.min(az, bz) - w, Math.max(ax, bx) + w, Math.max(az, bz) + w, (b) => b.reaches.push(r));
    }
  }
  for (const t of REGION.tarns) {
    const p: Pool = { x: t.x, z: t.z, r: t.r, y: t.y };
    cover(t.x - t.r, t.z - t.r, t.x + t.r, t.z + t.r, (b) => b.pools.push(p));
  }
  return map;
}

/** What the water is at a point: its surface's height, how deep it is over the ground, and the current (m/s east, south). */
export interface WaterHere {
  surface: number;
  depth: number;
  current: [number, number];
}

/**
 * The water at (x, z), or null where there is none. `out` is filled and returned (to spare
 * the garbage collector: the wheels and the body ask this many times a tick).
 */
export function waterAt(x: number, z: number, out: WaterHere = { surface: 0, depth: 0, current: [0, 0] }): WaterHere | null {
  buckets ??= build();
  const b = buckets.get(key(Math.floor(x / BUCKET), Math.floor(z / BUCKET))) ?? EMPTY;
  // (The sea, W4: wherever the ground is below its level. A quick way out where there is none.)
  const sea = REGION.seaLevel;
  if (b === EMPTY && (sea === null || groundHeight(x, z) >= sea)) return null;
  let best: number | null = null;
  // (The nearest stretch of burn decides: at a bend or where burns meet, the water here is the nearest one's.)
  let bestD = Infinity;
  let cx = 0;
  let cz = 0;
  // (In spate the burns and tarns stand higher, and the burns spread beyond their channel's drawn edge: sim/weather.ts.)
  const f = floodNow();
  const up = f * CONFIG.weather.flood.rise;
  const widen = f > 0 ? CONFIG.weather.flood.widen : 0;
  let ground: number | null = null;
  for (const r of b.reaches) {
    const dx = r.bx - r.ax;
    const dz = r.bz - r.az;
    const l2 = dx * dx + dz * dz || 1;
    const u = Math.min(1, Math.max(0, ((x - r.ax) * dx + (z - r.az) * dz) / l2));
    const d = len2(r.ax + dx * u - x, r.az + dz * u - z);
    if (d > r.half + widen) continue;
    const y = r.ay + (r.by - r.ay) * u + up;
    // (Beyond the channel's edge only where the risen water stands over the ground.)
    if (d > r.half && y <= (ground ??= groundHeight(x, z))) continue;
    if (d < bestD) {
      bestD = d;
      best = y;
      // The current: along the reach, downstream, fastest at its middle line and slack at its
      // edges; quicker in spate (`made.water.spate` times at the full).
      const l = Math.sqrt(l2);
      const v = r.current * r.down * (1 - Math.min(1, d / (r.half + widen)) ** 2) * (1 + (CONFIG.made.water.spate - 1) * f);
      cx = (dx / l) * v;
      cz = (dz / l) * v;
    }
  }
  for (const p of b.pools) {
    if (len2(p.x - x, p.z - z) < p.r && (best === null || p.y + up > best)) {
      best = p.y + up;
      cx = 0;
      cz = 0;
    }
  }
  if (sea !== null && (ground ??= groundHeight(x, z)) < sea && (best === null || sea > best)) {
    best = sea;
    cx = 0;
    cz = 0;
  }
  if (best === null) return null;
  out.surface = best;
  out.depth = Math.max(0, best - (ground ?? groundHeight(x, z)));
  out.current[0] = cx;
  out.current[1] = cz;
  return out;
}

const scratch: WaterHere = { surface: 0, depth: 0, current: [0, 0] };

/** The water's surface height at (x, z), or null if there is no water there. */
export function waterSurface(x: number, z: number): number | null {
  return waterAt(x, z, scratch)?.surface ?? null;
}

/** How deep the water is over the ground at (x, z) (m; 0 where there is none). */
export function waterDepth(x: number, z: number): number {
  return waterAt(x, z, scratch)?.depth ?? 0;
}

/** The nearest water of one sort to a listener: the nearest point of its edge, how far, and what it is like there. */
export interface WaterNear {
  x: number;
  z: number;
  y: number;
  /** How far away the edge is (m): 0 if you stand in it. */
  d: number;
  /** How fast it runs there (m/s, as designed) and how wide the burn is (m); a tarn or the sea has none. */
  current: number;
  width: number;
}

/**
 * The nearest running burn and the nearest still water (a tarn) within `radius` m of (x, z), for
 * the sound of them (audio/ambience.ts): the burn's by its nearest bit of ribbon. It looks at
 * the squares round, so it is some tens of short sums: ask a few times a second, not every frame.
 */
export function nearestWater(x: number, z: number, radius: number): { burn: WaterNear | null; still: WaterNear | null } {
  buckets ??= build();
  let burn: WaterNear | null = null;
  let still: WaterNear | null = null;
  const seen = new Set<Reach | Pool>();
  for (let i = Math.floor((x - radius) / BUCKET); i <= Math.floor((x + radius) / BUCKET); i++) {
    for (let j = Math.floor((z - radius) / BUCKET); j <= Math.floor((z + radius) / BUCKET); j++) {
      const b = buckets.get(key(i, j));
      if (!b) continue;
      for (const r of b.reaches) {
        if (seen.has(r)) continue;
        seen.add(r);
        const dx = r.bx - r.ax;
        const dz = r.bz - r.az;
        const u = Math.min(1, Math.max(0, ((x - r.ax) * dx + (z - r.az) * dz) / (dx * dx + dz * dz || 1)));
        const px = r.ax + dx * u;
        const pz = r.az + dz * u;
        const d = Math.max(0, len2(px - x, pz - z) - r.half);
        if (d < radius && (!burn || d < burn.d)) burn = { x: px, z: pz, y: r.ay + (r.by - r.ay) * u, d, current: r.current, width: r.half * 2 };
      }
      for (const p of b.pools) {
        if (seen.has(p)) continue;
        seen.add(p);
        const d = Math.max(0, len2(p.x - x, p.z - z) - p.r);
        if (d < radius && (!still || d < still.d)) {
          // (The point on its edge toward you.)
          const l = len2(x - p.x, z - p.z) || 1;
          const k = Math.min(1, p.r / l);
          still = { x: p.x + (x - p.x) * k, z: p.z + (z - p.z) * k, y: p.y, d, current: 0, width: p.r * 2 };
        }
      }
    }
  }
  return { burn, still };
}

/** The nearest sea within `radius` m of (x, z) (null where the place has none): found by looking round for ground below the sea's level. */
export function nearestSea(x: number, z: number, radius: number): WaterNear | null {
  const sea = REGION.seaLevel;
  if (sea === null) return null;
  const STEP = 12;
  let best: WaterNear | null = null;
  for (let a = 0; a < 16; a++) {
    const dx = Math.cos((a * Math.PI) / 8);
    const dz = Math.sin((a * Math.PI) / 8);
    for (let d = 0; d <= radius; d += STEP) {
      if (best && d >= best.d) break;
      const px = x + dx * d;
      const pz = z + dz * d;
      if (groundHeight(px, pz) < sea) {
        best = { x: px, z: pz, y: sea, d, current: 0, width: 0 };
        break;
      }
    }
  }
  return best;
}
