import { toBarn, toWorld as barnToWorld } from '../world/barnPlan';
import { overPit, pitDrop, pitPlan } from '../world/pit';
import { CONFIG } from '../config';
import { clamp, len2, len3 } from '../core/math';
import { ANCHOR_HEIGHT, REGION, type Anchor } from '../world/region';

/**
 * The ground: the region's heights on a square grid, and its softness (0 hard, 1 bog) on a
 * finer one. The same numbers make the drawn ground (view/terrainView.ts), and
 * groundHeight() reads the same triangles, so feet and wheels agree with what you see.
 * Every cell is split on the diagonal from its (+x, -z) corner to its (-x, +z) corner.
 */
export const FIELD_X = REGION.sizeX;
export const FIELD_Z = REGION.sizeZ;
export const CELL = REGION.cell;
export const GRID_NX = REGION.nx;
export const GRID_NZ = REGION.nz;
const HALF_X = FIELD_X / 2;
const HALF_Z = FIELD_Z / 2;
const H = REGION.heights;

/** Height at grid point (col, row), clamped to the field's edge. */
export const gridHeight = (col: number, row: number): number => H[clamp(row, 0, GRID_NZ - 1) * GRID_NX + clamp(col, 0, GRID_NX - 1)];

/**
 * FINE GROUND (Region.fine): squares of the grid whose ground is held finer than the grid. Read
 * there on the fine points' own triangles (split on the same diagonal), so a wheel feels a hole
 * or a ledge smaller than a grid cell.
 */
const FINE = REGION.fine ?? null;
const FT = FINE ? FINE.tile : 1;
/** Fine points to a grid cell, and along a fine square's side. */
const FK = FINE ? Math.round(CELL / FINE.cell) : 1;
const FN = FT * FK + 1;
/** The fine heights of the square that grid cell (col, row) is in, or null. */
export const fineTile = (col: number, row: number): Float32Array | null => (FINE ? (FINE.tiles[Math.floor(row / FT) * FINE.across + Math.floor(col / FT)] ?? null) : null);
/** Fine points along a fine square's side, and to a grid cell (1 where the place has none). */
export const FINE_SIDE = FN;
export const FINE_PER_CELL = FK;

/**
 * The SURVEYED ground's height at (x, z) in metres: on the same triangles as the drawn ground.
 * Without the barn's pit (it is drawn by the barn, not the ground), so the drawing of the ground
 * reads this; everything that stands, rolls or walks reads `groundHeight`.
 */
export function surveyHeight(x: number, z: number): number {
  const fc = clamp((x + HALF_X) / CELL, 0, GRID_NX - 1.0001);
  const fr = clamp((z + HALF_Z) / CELL, 0, GRID_NZ - 1.0001);
  const c = Math.floor(fc);
  const r = Math.floor(fr);
  if (FINE) {
    const tc = Math.floor(c / FT);
    const tr = Math.floor(r / FT);
    const t = FINE.tiles[tr * FINE.across + tc];
    if (t) {
      const gc = Math.min((fc - tc * FT) * FK, FN - 1.0001);
      const gr = Math.min((fr - tr * FT) * FK, FN - 1.0001);
      const ic = Math.floor(gc);
      const ir = Math.floor(gr);
      const a = gc - ic;
      const b = gr - ir;
      const i = ir * FN + ic;
      if (a + b <= 1) return t[i] + a * (t[i + 1] - t[i]) + b * (t[i + FN] - t[i]);
      return t[i + FN + 1] + (1 - a) * (t[i + FN] - t[i + FN + 1]) + (1 - b) * (t[i + 1] - t[i + FN + 1]);
    }
  }
  const u = fc - c;
  const v = fr - r;
  const h00 = H[r * GRID_NX + c];
  const h10 = H[r * GRID_NX + c + 1];
  const h01 = H[(r + 1) * GRID_NX + c];
  const h11 = H[(r + 1) * GRID_NX + c + 1];
  // The diagonal from (+x, -z) to (-x, +z): the near triangle below u + v = 1, the far above.
  if (u + v <= 1) return h00 + u * (h10 - h00) + v * (h01 - h00);
  return h11 + (1 - u) * (h01 - h11) + (1 - v) * (h10 - h11);
}

/**
 * THE BARN'S INSPECTION PIT (change set 284; world/pit.ts, CONFIG.made.barn.pit): where the ground
 * is the pit's floor or a tread of its steps, below the barn's floor (the survey's height at the
 * barn's middle, where its slab is drawn). `PIT_BOX` is the pit's mouth as a box in the estate's
 * axes, so all but a few points of the ground are passed by four comparisons.
 */
const PIT = REGION.barn ? pitPlan() : null;
const BARN = REGION.barn ?? null;
/** The barn's floor (m): the survey at its middle, as view/sceneryView.ts lays its slab. */
export const BARN_FLOOR = BARN ? surveyHeight(BARN.x, BARN.z) : 0;
const PIT_BOX = [Infinity, -Infinity, Infinity, -Infinity];
if (PIT && BARN) {
  for (const lx of [PIT.x - PIT.half, PIT.x + PIT.half])
    for (const lz of [PIT.from, PIT.to]) {
      const [x, z] = barnToWorld(BARN, lx, lz);
      PIT_BOX[0] = Math.min(PIT_BOX[0], x);
      PIT_BOX[1] = Math.max(PIT_BOX[1], x);
      PIT_BOX[2] = Math.min(PIT_BOX[2], z);
      PIT_BOX[3] = Math.max(PIT_BOX[3], z);
    }
}
const PIT_COS = BARN ? Math.cos(BARN.yaw) : 1;
const PIT_SIN = BARN ? Math.sin(BARN.yaw) : 0;

/** Ground height at (x, z) in metres: the survey's triangles, and the barn's pit. */
export function groundHeight(x: number, z: number): number {
  if (PIT && x > PIT_BOX[0] && x < PIT_BOX[1] && z > PIT_BOX[2] && z < PIT_BOX[3]) {
    // (toBarn, written out: this is read by every wheel several times a step.)
    const ox = x - BARN!.x;
    const oz = z - BARN!.z;
    const d = pitDrop(PIT, ox * PIT_COS - oz * PIT_SIN, ox * PIT_SIN + oz * PIT_COS);
    if (d > 0) return BARN_FLOOR - d;
  }
  return surveyHeight(x, z);
}

/**
 * Down in the barn's pit: (x, z) over its mouth with your feet at `feet` more than `pit.deep` m
 * below the floor (so on its floor or its lower treads, not on its top steps).
 */
export function inPit(x: number, z: number, feet: number): boolean {
  if (!PIT || !BARN || feet > BARN_FLOOR - CONFIG.made.barn.pit.deep) return false;
  const [lx, lz] = toBarn(BARN, x, z);
  return overPit(PIT, lx, lz);
}

/**
 * Kept between the pit's walls while down in it (`inPit`): (x, z) moved, in place, to `pit.body`
 * m inside its sides and front end. Its back end is its steps: you walk up them and out.
 */
export function keepInPit(p: { x: number; z: number }): void {
  if (!PIT || !BARN) return;
  const m = CONFIG.made.barn.pit.body;
  const [lx, lz] = toBarn(BARN, p.x, p.z);
  const cx = clamp(lx, PIT.x - PIT.half + m, PIT.x + PIT.half - m);
  const cz = Math.max(lz, PIT.from + m);
  if (cx === lx && cz === lz) return;
  const [x, z] = barnToWorld(BARN, cx, cz);
  p.x = x;
  p.z = z;
}

/** Ground normal at (x, z) (unit), from central differences over a wheel's footprint. */
export function groundNormal(x: number, z: number, out: [number, number, number] = [0, 1, 0]): [number, number, number] {
  const e = 0.4;
  const dx = (groundHeight(x + e, z) - groundHeight(x - e, z)) / (2 * e);
  const dz = (groundHeight(x, z + e) - groundHeight(x, z - e)) / (2 * e);
  const l = len3(dx, 1, dz);
  out[0] = -dx / l;
  out[1] = 1 / l;
  out[2] = -dz / l;
  return out;
}

const SN = REGION.softNx;
const SNZ = REGION.softNz;
const SC = REGION.softCell;
const S = REGION.softness;

/** The ground's softness at (x, z): 0 hard, 1 bog (between the map's points, blended). */
export function softnessAt(x: number, z: number): number {
  const fc = clamp((x + HALF_X) / SC, 0, SN - 1.0001);
  const fr = clamp((z + HALF_Z) / SC, 0, SNZ - 1.0001);
  const c = Math.floor(fc);
  const r = Math.floor(fr);
  const u = fc - c;
  const v = fr - r;
  const i = r * SN + c;
  return ((S[i] * (1 - u) + S[i + 1] * u) * (1 - v) + (S[i + SN] * (1 - u) + S[i + SN + 1] * u) * v) / 255;
}

/** Is (x, z) inside the field (with a margin, m)? */
/** What the ground is made of at a point: 0 grass, 1 gravel, 2 tarmac, 3 a track's bare earth (the nearest point of the softness grid). */
export function surfaceAt(x: number, z: number): number {
  const c = Math.round((x + HALF_X) / REGION.softCell);
  const r = Math.round((z + HALF_Z) / REGION.softCell);
  if (c < 0 || r < 0 || c >= REGION.softNx || r >= REGION.softNz) return 0;
  return REGION.surface[r * REGION.softNx + c];
}

export const inField = (x: number, z: number, margin = 0): boolean => Math.abs(x) <= HALF_X - margin && Math.abs(z) <= HALF_Z - margin;

/** Where the cable goes round an anchor (world). */
export function anchorPoint(a: Anchor): [number, number, number] {
  return [a.x, groundHeight(a.x, a.z) + ANCHOR_HEIGHT[a.kind], a.z];
}

/**
 * Every grown tree takes the winch (owner, 17 Nov 2026: "all trees should be usable by
 * winches"): the plantation's too, as anchors named `plant-<its index>` (not listed in
 * REGION.anchors, of which there are a few hundred, against some ten thousand of these).
 * A young tree round a wreck (smaller than `CONFIG.scenery.plantAnchorSize`) does not.
 */
export function plantAnchor(i: number): Anchor | null {
  const t = REGION.trees[i];
  return t && t[2] >= CONFIG.scenery.plantAnchorSize ? { id: `plant-${i}`, kind: 'tree', x: t[0], z: t[1] } : null;
}

export const anchorById = (id: string | null): Anchor | null => {
  if (!id) return null;
  if (id.startsWith('plant-')) return plantAnchor(Number(id.slice(6)));
  return REGION.anchors.find((a) => a.id === id) ?? null;
};

/** Solid uprights the truck can't drive through (and you can't walk through): the anchors and the gateposts. */
export interface Obstacle {
  x: number;
  z: number;
  r: number;
}
/** The shed's size (m): width across its open front, depth, and the heights of its front and back eaves. */
export const SHED = { width: 5.4, depth: 3.8, front: 2.6, back: 2.15 } as const;

/** The shed's back and side walls, as a row of posts close enough that nothing gets between them. */
function shedWalls(): Obstacle[] {
  const s = REGION.shed;
  if (!s) return [];
  const out: Obstacle[] = [];
  const at = (lx: number, lz: number): Obstacle => ({ x: s.x + lx * Math.cos(s.yaw) + lz * Math.sin(s.yaw), z: s.z - lx * Math.sin(s.yaw) + lz * Math.cos(s.yaw), r: 0.3 });
  const hw = SHED.width / 2;
  const hd = SHED.depth / 2;
  for (let x = -hw; x <= hw + 1e-6; x += 0.5) out.push(at(x, hd));
  for (let z = -hd; z <= hd + 1e-6; z += 0.5) out.push(at(-hw, z), at(hw, z));
  return out;
}

/** The barn's back and side walls (world/barnPlan.ts), as posts close enough that nothing gets between them; its front is open. */
function barnWalls(): Obstacle[] {
  const b = REGION.barn;
  if (!b) return [];
  const B = CONFIG.made.barn;
  const out: Obstacle[] = [];
  const at = (lx: number, lz: number): Obstacle => {
    const [x, z] = barnToWorld(b, lx, lz);
    return { x, z, r: 0.3 };
  };
  const hw = B.width / 2;
  const hd = B.depth / 2;
  for (let x = -hw; x <= hw + 1e-6; x += 0.5) out.push(at(x, hd));
  for (let z = -hd; z <= hd + 1e-6; z += 0.5) out.push(at(-hw, z), at(hw, z));
  return out;
}

/** A building's walls, as a ring of posts round its footprint. */
function buildingWalls(): Obstacle[] {
  const out: Obstacle[] = [];
  for (const b of REGION.buildings) {
    const [w, d] = CONFIG.scenery.footprint[b.kind];
    const at = (lx: number, lz: number): Obstacle => ({ x: b.x + lx * Math.cos(b.yaw) + lz * Math.sin(b.yaw), z: b.z - lx * Math.sin(b.yaw) + lz * Math.cos(b.yaw), r: 0.45 });
    // (A byre's front, toward its track, is open: a truck stands in it.)
    for (let x = -w / 2; x <= w / 2 + 1e-6; x += 0.8) out.push(...(b.kind === 'byre' ? [] : [at(x, -d / 2)]), at(x, d / 2));
    for (let z = -d / 2; z <= d / 2 + 1e-6; z += 0.8) out.push(at(-w / 2, z), at(w / 2, z));
  }
  return out;
}

export const OBSTACLES: Obstacle[] = [
  // The plantation's trees, by their trunks (CONFIG.scenery.plantTrunk times their size).
  ...REGION.trees.flatMap(([x, z, size]) => (size >= CONFIG.scenery.plantAnchorSize ? [{ x, z, r: CONFIG.scenery.plantTrunk * size }] : [])),
  ...shedWalls(),
  ...barnWalls(),
  ...buildingWalls(),
  ...REGION.anchors.map((a) => ({ x: a.x, z: a.z, r: a.kind === 'tree' ? 0.4 : 0.22 })),
  // Boulders (a little inside their drawn size: they are rounded).
  ...REGION.rocks.map(([x, z, r]) => ({ x, z, r: r * 0.85 })),
  ...REGION.gates.flatMap((g) => {
    const half = g.width / 2 + 0.15;
    // The posts stand either side of the opening, across the gate's heading.
    const cx = Math.cos(g.yaw) * half;
    const cz = -Math.sin(g.yaw) * half;
    return [
      { x: g.x - cx, z: g.z - cz, r: 0.2 },
      { x: g.x + cx, z: g.z + cz, r: 0.2 },
    ];
  }),
];

/**
 * The obstacles and anchors by where they stand: a grid of `GRID` m squares, so that what is
 * near a wheel or a hand is found without looking at every tree on the estate.
 */
const GRID = 8;
const key = (x: number, z: number): number => (Math.floor(z / GRID) + 4096) * 8192 + (Math.floor(x / GRID) + 4096);
const obstacleGrid = new Map<number, Obstacle[]>();
for (const o of OBSTACLES) {
  const k = key(o.x, o.z);
  let list = obstacleGrid.get(k);
  if (!list) obstacleGrid.set(k, (list = []));
  list.push(o);
}
/** The obstacles within about `r` m of (x, z) (every one in the grid squares that reach that far). */
export function obstaclesNear(x: number, z: number, r: number, out: Obstacle[] = []): Obstacle[] {
  out.length = 0;
  // (A truck thrown out of the world has no place: nothing is near her.)
  if (!Number.isFinite(x + z + r) || r > 1000) return out;
  for (let gz = Math.floor((z - r) / GRID); gz <= Math.floor((z + r) / GRID); gz++)
    for (let gx = Math.floor((x - r) / GRID); gx <= Math.floor((x + r) / GRID); gx++) {
      const list = obstacleGrid.get(key(gx * GRID, gz * GRID));
      if (list) for (const o of list) out.push(o);
    }
  return out;
}
const anchorGrid = new Map<number, Anchor[]>();
const addAnchor = (a: Anchor): void => {
  const k = key(a.x, a.z);
  let list = anchorGrid.get(k);
  if (!list) anchorGrid.set(k, (list = []));
  list.push(a);
};
for (const a of REGION.anchors) addAnchor(a);
REGION.trees.forEach((_, i) => {
  const a = plantAnchor(i);
  if (a) addAnchor(a);
});
/** Every anchor (post or tree, the plantation's too) within `r` m of (x, z). */
export function anchorsNear(x: number, z: number, r: number): Anchor[] {
  const out: Anchor[] = [];
  if (!Number.isFinite(x + z + r) || r > 1000) return out;
  for (let gz = Math.floor((z - r) / GRID); gz <= Math.floor((z + r) / GRID); gz++)
    for (let gx = Math.floor((x - r) / GRID); gx <= Math.floor((x + r) / GRID); gx++) {
      const list = anchorGrid.get(key(gx * GRID, gz * GRID));
      if (list) for (const a of list) if (len2(a.x - x, a.z - z) <= r) out.push(a);
    }
  return out;
}
