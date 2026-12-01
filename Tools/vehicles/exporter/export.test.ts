/**
 * DEAD IRON'S VEHICLES AS MESHES FOR UNREAL.
 *
 * Dead Iron draws every vehicle in code from boxes, drums and lofts (its src/view/truck/). This
 * builds those drawings in Node, exactly as the game does, and writes each vehicle out as separate
 * parts that can come off: one .glb per part (every place of Dead Iron's parts register: panels,
 * doors, wheels, engine, gearbox, radiator, starter...), her shell (the painted metal that never
 * comes off), her fixed frame and fittings, and her running gear. Plus one assembled .glb to look
 * at, and vehicle.json saying where every part goes, its pivot, hinge, grip, bolts, mass, what it
 * hangs on, and its surfaces.
 *
 * It is not run as a test: Tools/vehicles/export_vehicles.py copies this folder into a checkout of
 * Dead Iron at the pinned commit and runs it with that checkout's own vitest (so Dead Iron's code
 * is read in place and never copied into Dead Iron UE). Environment: DI_UE_OUT (where to write),
 * DI_UE_KINDS (comma-separated kinds).
 *
 * Frames. Dead Iron's design frame is x right, y up, forward -z, metres, origin on the ground
 * between the axles. glTF's is y up, forward +z, x LEFT, metres, so a point (x, y, z) is written
 * as (-x, y, -z). Unreal's glTF import turns that into its own (x forward, y right, z up, cm).
 *
 * Surfaces. Every triangle is given a surface tag from the paint and colour Dead Iron drew it
 * with (`surfaceOf`): "paint" for the body colour, "paint_frame", "paint_engine", "paint_trim",
 * and bare finishes (raw_steel, rubber, glass, lamp lenses...). Each tag is a glTF material, so
 * in Unreal each is a material slot of its own; a paint system drives the "paint*" slots per part
 * (colour, primer, bare metal after blasting) and leaves the rest alone. This is torque-shed-ue's
 * scheme (Data/Parts/Blender/index.json: surfaces with tag, finish, colour, metallic, roughness).
 *
 * Z-fighting. Flush faces between the pieces of one body are first settled the way Dead Iron
 * does it (src/view/settle.ts: the smaller face goes 2 mm back into its own piece). Then the
 * whole assembled vehicle is checked again (`fights`): any two same-facing faces of different
 * pieces still on one plane and overlapping by 1 cm² or more are pushed apart (the smaller
 * piece's face goes back `PUSH` into its own piece) and the count before and after goes in
 * vehicle.json.
 */
import { it } from 'vitest';
import * as THREE from 'three';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { stubCanvas } from '../../tests/geometryAudit';
import { writeGlb, type GlbMaterial, type GlbNode, type Prim } from './glb';
import { steelEye, towHook } from './hooks';

type V3 = [number, number, number];
type Any = any; // eslint-disable-line @typescript-eslint/no-explicit-any

/** How far a face still fighting another is pushed back into its own piece (m). */
const PUSH = 0.0025;
/** Faces this close to one plane fight in the depth buffer (m). */
const PLANE = 0.0015;
/** Overlaps smaller than this don't count (m², 1 cm²). */
const MIN_AREA = 1e-4;
/** Normals are smoothed across edges sharper than this only (degrees): round parts look round, boxes stay boxes. */
const SMOOTH_DEG = 35;

// ------------------------------------------------------------------ surfaces

export interface Surface {
  tag: string;
  finish: string;
  paintable: boolean;
  metallic: number;
  roughness: number;
  alpha?: number;
}
export const SURFACES: Record<string, Surface> = {
  paint: { tag: 'paint', finish: 'paint', paintable: true, metallic: 0, roughness: 0.75 },
  paint_frame: { tag: 'paint_frame', finish: 'paint', paintable: true, metallic: 0, roughness: 0.7 },
  paint_engine: { tag: 'paint_engine', finish: 'paint', paintable: true, metallic: 0, roughness: 0.6 },
  paint_trim: { tag: 'paint_trim', finish: 'paint', paintable: true, metallic: 0, roughness: 0.6 },
  raw_steel: { tag: 'raw_steel', finish: 'cat_raw_steel', paintable: false, metallic: 1, roughness: 0.55 },
  black_metal: { tag: 'black_metal', finish: 'cat_black_metal', paintable: false, metallic: 0.6, roughness: 0.6 },
  brass: { tag: 'brass', finish: 'brass', paintable: false, metallic: 1, roughness: 0.4 },
  rubber: { tag: 'rubber', finish: 'cat_rubber', paintable: false, metallic: 0, roughness: 0.9 },
  canvas: { tag: 'canvas', finish: 'cat_fabric', paintable: false, metallic: 0, roughness: 0.95 },
  wood: { tag: 'wood', finish: 'wood', paintable: false, metallic: 0, roughness: 0.85 },
  glass: { tag: 'glass', finish: 'glass', paintable: false, metallic: 0, roughness: 0.05, alpha: 0.35 },
  lamp_lens: { tag: 'lamp_lens', finish: 'lens', paintable: false, metallic: 0, roughness: 0.1 },
  lamp_red: { tag: 'lamp_red', finish: 'lens_red', paintable: false, metallic: 0, roughness: 0.1 },
  lamp_amber: { tag: 'lamp_amber', finish: 'lens_amber', paintable: false, metallic: 0, roughness: 0.1 },
};

/** sRGB of a linear colour, 0..1. */
const toSrgb = (c: number): number => (c <= 0.0031308 ? 12.92 * c : 1.055 * Math.pow(c, 1 / 2.4) - 0.055);
const hexRgb = (h: number): V3 => [((h >> 16) & 255) / 255, ((h >> 8) & 255) / 255, (h & 255) / 255];
const near = (a: V3, h: number, tol: number): boolean => {
  const b = hexRgb(h);
  return Math.abs(a[0] - b[0]) + Math.abs(a[1] - b[1]) + Math.abs(a[2] - b[2]) < tol;
};
// Dead Iron's own colours (src/view/truck/layout.ts PAINT) for the things that are never paint.
const GLASS = [0xa9c3cf];
const LAMP = 0xe9e3c9;
const LAMP_RED = 0x8e2b22;
const LAMP_AMBER = 0xc98522;
const BRASS = 0xa8873e;

/** A triangle's surface, from the paint tile Dead Iron drew it with and its colour (linear RGB). */
export function surfaceOf(paint: string, linear: V3, transparent: boolean): string {
  if (transparent) return 'glass';
  const c: V3 = [toSrgb(linear[0]), toSrgb(linear[1]), toSrgb(linear[2])];
  if (GLASS.some((g) => near(c, g, 0.12))) return 'glass';
  // (Her body's own paint tile first: the Wayfarer's red is within a shade of Dead Iron's tail-lamp red.)
  if (paint === 'army') return 'paint';
  if (near(c, LAMP, 0.15)) return 'lamp_lens';
  if (near(c, LAMP_RED, 0.12)) return 'lamp_red';
  if (near(c, LAMP_AMBER, 0.12)) return 'lamp_amber';
  if (near(c, BRASS, 0.12)) return 'brass';
  const hi = Math.max(...c);
  const lo = Math.min(...c);
  const sat = hi > 0 ? (hi - lo) / hi : 0;
  switch (paint) {
    case 'army':
      return 'paint';
    case 'chassis':
      return 'paint_frame';
    case 'machinery':
      return sat > 0.6 && hi > 0.45 ? 'brass' : 'paint_engine';
    case 'chequer':
      return sat > 0.2 ? 'paint' : 'raw_steel';
    case 'rubber':
    case 'mat':
      return 'rubber';
    case 'canvas':
      return 'canvas';
    case 'planks':
      return 'wood';
    case 'bare':
    case 'rust':
      return 'raw_steel';
    case 'core':
    case 'crackle':
      return 'black_metal';
  }
  // No tile: by its colour. Coloured: a painted trim; near black: black metal; grey: bare steel.
  if (sat > 0.3 && hi > 0.15) return 'paint_trim';
  if (hi < 0.2) return 'black_metal';
  return 'raw_steel';
}

// ------------------------------------------------------------------ triangles

/** One triangle of a part, design frame, with its colour (linear), surface and the piece it came from. */
interface Tri {
  p: [THREE.Vector3, THREE.Vector3, THREE.Vector3];
  col: V3;
  surface: string;
  piece: number;
  /**
   * Where rust starts on it (Dead Iron view/geometry.ts `rustBoxes`, sim/rustField.ts `rustProne`):
   * each corner's distances to its piece's edges along the piece's two largest ways, [lo A, hi A,
   * lo B, hi B], m; a lying piece's lo B is written as -1 - lo B (Dead Iron adds 100, which Unreal's 16-bit UVs
   * can't hold to the centimetre). All 0: unknown. Written as TEXCOORD_1 and TEXCOORD_2
   * (Docs/Condition.md), read by the paint material's rust and by Sim/Condition.
   */
  box?: [number[], number[], number[]];
}

let pieceCount = 0;
/** A geometry's triangles (design frame after `m`), each given its surface. */
function trisOf(g: THREE.BufferGeometry, m: THREE.Matrix4 | null, paints: readonly string[], transparent: boolean, piece = pieceCount++): Tri[] {
  const pos = g.attributes.position;
  if (!pos || !pos.count) return [];
  const col = g.attributes.color;
  const paint = g.attributes.paint;
  const rb = g.attributes.rustBox;
  const idx = g.index;
  const n = idx ? idx.count : pos.count;
  const flip = m ? m.determinant() < 0 : false;
  const out: Tri[] = [];
  const at = (i: number): number => (idx ? idx.getX(i) : i);
  for (let i = 0; i + 2 < n; i += 3) {
    const k = [at(i), at(i + 1), at(i + 2)];
    const p = k.map((j) => {
      const v = new THREE.Vector3().fromBufferAttribute(pos, j);
      return m ? v.applyMatrix4(m) : v;
    }) as [THREE.Vector3, THREE.Vector3, THREE.Vector3];
    if (flip) [p[1], p[2]] = [p[2], p[1]];
    const c: V3 = col ? [(col.getX(k[0]) + col.getX(k[1]) + col.getX(k[2])) / 3, (col.getY(k[0]) + col.getY(k[1]) + col.getY(k[2])) / 3, (col.getZ(k[0]) + col.getZ(k[1]) + col.getZ(k[2])) / 3] : [0.5, 0.5, 0.5];
    const pi = paint ? Math.round(paint.getX(k[0])) : 0;
    const area = new THREE.Vector3().crossVectors(p[1].clone().sub(p[0]), p[2].clone().sub(p[0])).length() / 2;
    if (area < 1e-9) continue;
    // (Dead Iron's lying piece, lo B + 100, as -1 - lo B: see Tri.box.)
    const lo = (b: number): number => (b > 50 ? -1 - (b - 100) : b);
    const box = rb ? (k.map((j) => [rb.getX(j), rb.getY(j), lo(rb.getZ(j)), rb.getW(j)]) as [number[], number[], number[]]) : undefined;
    if (box && flip) [box[1], box[2]] = [box[2], box[1]];
    out.push({ p, col: c, surface: surfaceOf(paints[pi - 1] ?? 'none', c, transparent), piece, box });
    const sa = g.attributes.src;   // (--trace: which line drew it, and where its middle is, in vehicle.json's frame)
    if (sa) (globalThis as Any).__trace.push([Math.round(sa.getX(k[0])), +(-(p[0].x + p[1].x + p[2].x) / 3).toFixed(4), +((p[0].y + p[1].y + p[2].y) / 3).toFixed(4), +(-(p[0].z + p[1].z + p[2].z) / 3).toFixed(4)]);
  }
  return out;
}

/** Every mesh under `root` (design frame), skipping what `skip` says. Glass by its material. */
function meshTris(root: THREE.Object3D, toDesign: THREE.Matrix4, paints: readonly string[], skip: (o: THREE.Mesh) => boolean): Tri[] {
  const out: Tri[] = [];
  root.updateWorldMatrix(true, true);
  root.traverse((o: Any) => {
    if (!o.isMesh || o.isInstancedMesh || skip(o)) return;
    for (let p: THREE.Object3D | null = o; p; p = p.parent) if (!p.visible) return;
    const mat = Array.isArray(o.material) ? o.material[0] : o.material;
    if (mat?.visible === false) return;
    const m = toDesign.clone().multiply(o.matrixWorld);
    out.push(...splitPieces(trisOf(o.geometry, m, paints, !!mat?.transparent)));
  });
  return out;
}

/**
 * A merged mesh is many shapes in one: each set of triangles joined by shared corners is given a
 * piece of its own, so the z-fighting check sees shapes merged into one mesh that overlap.
 */
function splitPieces(tris: Tri[]): Tri[] {
  const parent = tris.map((_, i) => i);
  const find = (i: number): number => {
    while (parent[i] !== i) i = parent[i] = parent[parent[i]];
    return i;
  };
  const first = new Map<string, number>();
  tris.forEach((t, i) => {
    for (const v of t.p) {
      const k = `${v.x.toFixed(5)},${v.y.toFixed(5)},${v.z.toFixed(5)}`;
      const j = first.get(k);
      if (j === undefined) first.set(k, i);
      else parent[find(i)] = find(j);
    }
  });
  const ids = new Map<number, number>();
  tris.forEach((t, i) => {
    const r = find(i);
    let id = ids.get(r);
    if (id === undefined) ids.set(r, (id = pieceCount++));
    t.piece = id;
  });
  return tris;
}

// ------------------------------------------------------------------ lamps told from panels

/** The biggest a lamp's lens gets (m, its longest way): Dead Iron's largest, the Wayfarer's tail lamps, are 0.4. */
const LAMP_MOST = 0.6;
/** A lamp-coloured shape bigger than this (m², all its sides) is more than a knob on her dash... */
const KNOB_AREA = 0.05;
/** ...and is a lens only in Dead Iron's own lamp colour, near enough exactly (sum of sRGB differences). */
const LAMP_EXACT = 0.03;
const LAMP_OF: Record<string, number> = { lamp_lens: LAMP, lamp_red: LAMP_RED, lamp_amber: LAMP_AMBER };

/**
 * `surfaceOf` tells a lamp by its colour, and some of Dead Iron's body panels are drawn without a paint
 * tile in a colour within a shade of a lamp's: the Wayfarer's red roof is a shade off the tail lamps' red,
 * the Scout's pale roof, sides and wheel centres a shade off the headlamps' cream. Exported as lenses, a
 * roof was drawn as lamp glass (0.3.0-b5: "the vehicle has no roof"). So each lamp-coloured shape
 * (triangles of one surface joined at their corners) is looked at again: longer than LAMP_MOST, or bigger
 * than a knob and not in the lamp's own colour, it is a painted panel and is given 'paint'.
 * The shapes it changed, as "surface length area".
 */
function lampsTold(tris: Tri[]): string[] {
  const lamp = tris.filter((t) => t.surface.startsWith('lamp_'));
  const parent = lamp.map((_, i) => i);
  const find = (i: number): number => {
    while (parent[i] !== i) i = parent[i] = parent[parent[i]];
    return i;
  };
  const first = new Map<string, number>();
  lamp.forEach((t, i) => {
    for (const v of t.p) {
      const k = `${t.surface}:${v.x.toFixed(4)},${v.y.toFixed(4)},${v.z.toFixed(4)}`;
      const j = first.get(k);
      if (j === undefined) first.set(k, i);
      else parent[find(i)] = find(j);
    }
  });
  const groups = new Map<number, Tri[]>();
  lamp.forEach((t, i) => {
    const r = find(i);
    const l = groups.get(r);
    if (l) l.push(t);
    else groups.set(r, [t]);
  });
  const changed: string[] = [];
  for (const l of groups.values()) {
    const box = new THREE.Box3();
    let area = 0;
    const col: V3 = [0, 0, 0];
    for (const t of l) {
      for (const v of t.p) box.expandByPoint(v);
      const a = new THREE.Vector3().crossVectors(t.p[1].clone().sub(t.p[0]), t.p[2].clone().sub(t.p[0])).length() / 2;
      area += a;
      for (let k = 0; k < 3; k++) col[k] += t.col[k] * a;
    }
    const size = box.getSize(new THREE.Vector3());
    const most = Math.max(size.x, size.y, size.z);
    const want = hexRgb(LAMP_OF[l[0].surface] ?? 0);
    const off = col.reduce((s, c, k) => s + Math.abs(toSrgb(c / Math.max(area, 1e-12)) - want[k]), 0);
    if (most <= LAMP_MOST && (area <= KNOB_AREA || off <= LAMP_EXACT)) continue;
    changed.push(`${l[0].surface} ${most.toFixed(2)} m ${area.toFixed(2)} m²`);
    for (const t of l) t.surface = 'paint';
  }
  return changed;
}

// ------------------------------------------------------------------ z-fighting

/** A 2D convex polygon clipped by another. */
function clip(subject: [number, number][], clipper: [number, number][]): [number, number][] {
  let out = subject;
  for (let i = 0; i < clipper.length && out.length; i++) {
    const A = clipper[i];
    const B = clipper[(i + 1) % clipper.length];
    const inside = (P: [number, number]): boolean => (B[0] - A[0]) * (P[1] - A[1]) - (B[1] - A[1]) * (P[0] - A[0]) >= -1e-12;
    const inp = out;
    out = [];
    for (let j = 0; j < inp.length; j++) {
      const P = inp[j];
      const Q = inp[(j + 1) % inp.length];
      const pin = inside(P);
      const qin = inside(Q);
      if (pin) out.push(P);
      if (pin !== qin) {
        const dx = Q[0] - P[0];
        const dy = Q[1] - P[1];
        const ex = B[0] - A[0];
        const ey = B[1] - A[1];
        const den = dx * ey - dy * ex;
        if (Math.abs(den) < 1e-15) continue;
        const t = ((A[0] - P[0]) * ey - (A[1] - P[1]) * ex) / den;
        out.push([P[0] + dx * t, P[1] + dy * t]);
      }
    }
  }
  return out;
}
const area2 = (poly: [number, number][]): number => {
  let s = 0;
  for (let i = 0; i < poly.length; i++) {
    const a = poly[i];
    const b = poly[(i + 1) % poly.length];
    s += a[0] * b[1] - b[0] * a[1];
  }
  return Math.abs(s) / 2;
};

interface Fight {
  a: number;
  b: number;
  area: number;
  /** Triangles of each side that take part. */
  ta: Set<Tri>;
  tb: Set<Tri>;
  normal: THREE.Vector3;
  area_a: number;
  area_b: number;
}

/** Pairs of pieces with same-facing faces on one plane that overlap (glass left out: it is drawn after the solid). */
function fights(tris: Tri[]): Fight[] {
  interface F {
    t: Tri;
    n: THREE.Vector3;
    d: number;
    area: number;
  }
  const faces: F[] = [];
  for (const t of tris) {
    if (t.surface === 'glass') continue;
    const n = new THREE.Vector3().crossVectors(t.p[1].clone().sub(t.p[0]), t.p[2].clone().sub(t.p[0]));
    const L = n.length();
    if (L < 1e-8) continue;
    n.divideScalar(L);
    faces.push({ t, n, d: n.dot(t.p[0]), area: L / 2 });
  }
  const Q = 20;
  const D = 0.004;
  const buckets = new Map<string, number[]>();
  faces.forEach((f, i) => {
    const k = `${Math.round(f.n.x * Q)},${Math.round(f.n.y * Q)},${Math.round(f.n.z * Q)},${Math.round(f.d / D)}`;
    const l = buckets.get(k);
    if (l) l.push(i);
    else buckets.set(k, [i]);
  });
  const pairs = new Map<string, Fight>();
  const seen = new Set<string>();
  const proj = (f: F, v: THREE.Vector3, u: THREE.Vector3, w: THREE.Vector3): [number, number] => [v.dot(u), v.dot(w)];
  faces.forEach((f, i) => {
    const kx = Math.round(f.n.x * Q);
    const ky = Math.round(f.n.y * Q);
    const kz = Math.round(f.n.z * Q);
    const kd = Math.round(f.d / D);
    for (let dx = -1; dx <= 1; dx++)
      for (let dy = -1; dy <= 1; dy++)
        for (let dz = -1; dz <= 1; dz++)
          for (let dd = -1; dd <= 1; dd++) {
            const l = buckets.get(`${kx + dx},${ky + dy},${kz + dz},${kd + dd}`);
            if (!l) continue;
            for (const j of l) {
              if (j <= i) continue;
              const g = faces[j];
              if (g.t.piece === f.t.piece) continue;
              if (f.n.dot(g.n) < 0.999) continue;
              if (Math.abs(f.d - g.d) > PLANE) continue;
              const tk = `${i}|${j}`;
              if (seen.has(tk)) continue;
              seen.add(tk);
              const u = Math.abs(f.n.x) < 0.9 ? new THREE.Vector3(1, 0, 0) : new THREE.Vector3(0, 1, 0);
              u.sub(f.n.clone().multiplyScalar(u.dot(f.n))).normalize();
              const w = new THREE.Vector3().crossVectors(f.n, u);
              let A = f.t.p.map((v) => proj(f, v, u, w));
              let B = g.t.p.map((v) => proj(g, v, u, w));
              const orient = (P: [number, number][]): [number, number][] => ((P[1][0] - P[0][0]) * (P[2][1] - P[0][1]) - (P[1][1] - P[0][1]) * (P[2][0] - P[0][0]) < 0 ? [P[0], P[2], P[1]] : P);
              A = orient(A);
              B = orient(B);
              const ov = area2(clip(A, B));
              if (ov < 1e-7) continue;
              const a = Math.min(f.t.piece, g.t.piece);
              const b = Math.max(f.t.piece, g.t.piece);
              const key = `${a}|${b}`;
              let p = pairs.get(key);
              if (!p) pairs.set(key, (p = { a, b, area: 0, ta: new Set(), tb: new Set(), normal: f.n.clone(), area_a: 0, area_b: 0 }));
              p.area += ov;
              const [fa, fb] = f.t.piece === a ? [f, g] : [g, f];
              if (!p.ta.has(fa.t)) {
                p.ta.add(fa.t);
                p.area_a += fa.area;
              }
              if (!p.tb.has(fb.t)) {
                p.tb.add(fb.t);
                p.area_b += fb.area;
              }
            }
          }
  });
  return [...pairs.values()].filter((p) => p.area >= MIN_AREA);
}

/**
 * Pushes the smaller side of each fight back into its own piece: the vertices of its fighting
 * faces that lie on the plane move `PUSH` along the face's normal, inward. Every triangle of that
 * piece sharing those vertices moves with them, so the piece stays closed.
 */
function separate(tris: Tri[], list: Fight[], loose = false): void {
  const byPiece = new Map<number, Tri[]>();
  for (const t of tris) {
    const l = byPiece.get(t.piece);
    if (l) l.push(t);
    else byPiece.set(t.piece, [t]);
  }
  for (const f of list) {
    const [piece, faces] = f.area_a <= f.area_b ? [f.a, f.ta] : [f.b, f.tb];
    const n = [...faces][0];
    const nn = new THREE.Vector3().crossVectors(n.p[1].clone().sub(n.p[0]), n.p[2].clone().sub(n.p[0])).normalize();
    const d = nn.dot(n.p[0]);
    const keys = new Set<string>();
    const key = (v: THREE.Vector3): string => `${v.x.toFixed(5)},${v.y.toFixed(5)},${v.z.toFixed(5)}`;
    for (const t of faces) for (const v of t.p) if (loose || Math.abs(nn.dot(v) - d) < 4 * PLANE) keys.add(key(v));
    const moved = new Set<THREE.Vector3>();
    for (const t of byPiece.get(piece) ?? []) for (const v of t.p) if (keys.has(key(v))) moved.add(v);
    for (const v of moved) v.addScaledVector(nn, -PUSH);
  }
}

// ------------------------------------------------------------------ meshes out

/** design frame → glTF frame. */
const G = (v: THREE.Vector3): V3 => [-v.x, v.y, -v.z];
const g3 = (v: V3): V3 => [-v[0], v[1], -v[2]];

/**
 * The rust box for triangles their drawing gave none (Dead Iron's `rustBoxes`, view/geometry.ts, worked
 * out here the same way for each piece: its box in her design frame, its thinnest way the sheet's
 * thickness, A up when up is one of the other two, a lying piece's lo B as -1 - lo B). Parts drawn outside
 * `mergeParts` (her shell, wings, the engine...) otherwise have none, and only her height would count.
 */
function fillBoxes(tris: Tri[]): void {
  const byPiece = new Map<number, Tri[]>();
  for (const t of tris) {
    if (t.box) continue;
    const l = byPiece.get(t.piece);
    if (l) l.push(t);
    else byPiece.set(t.piece, [t]);
  }
  for (const list of byPiece.values()) {
    const lo = [Infinity, Infinity, Infinity];
    const hi = [-Infinity, -Infinity, -Infinity];
    for (const t of list)
      for (const v of t.p) {
        const a = [v.x, v.y, v.z];
        for (let c = 0; c < 3; c++) {
          lo[c] = Math.min(lo[c], a[c]);
          hi[c] = Math.max(hi[c], a[c]);
        }
      }
    const size = [hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]];
    const thin = size[0] <= size[1] && size[0] <= size[2] ? 0 : size[1] <= size[2] ? 1 : 2;
    const lying = thin === 1;
    const [A, B] = lying ? [0, 2] : [1, thin === 0 ? 2 : 0];
    for (const t of list)
      t.box = t.p.map((v) => {
        const a = [v.x, v.y, v.z];
        return [a[A] - lo[A], hi[A] - a[A], lying ? -1 - (a[B] - lo[B]) : a[B] - lo[B], hi[B] - a[B]];
      }) as [number[], number[], number[]];
  }
}

/** A part's triangles as one primitive per surface, about `pivot` (design frame), with smoothed normals and box UVs in metres. */
function primsOf(tris: Tri[], pivot: THREE.Vector3): { prims: Prim[]; count: number } {
  fillBoxes(tris);
  const bySurface = new Map<string, Tri[]>();
  for (const t of tris) {
    const l = bySurface.get(t.surface);
    if (l) l.push(t);
    else bySurface.set(t.surface, [t]);
  }
  const cos = Math.cos((SMOOTH_DEG * Math.PI) / 180);
  const prims: Prim[] = [];
  let count = 0;
  for (const [surface, list] of [...bySurface.entries()].sort()) {
    // Face normals in glTF's frame, and which faces meet at each point.
    const P = list.map((t) => t.p.map((v) => G(v.clone().sub(pivot))) as [V3, V3, V3]);
    const N = P.map(([a, b, c]) => {
      const n = new THREE.Vector3().crossVectors(new THREE.Vector3(b[0] - a[0], b[1] - a[1], b[2] - a[2]), new THREE.Vector3(c[0] - a[0], c[1] - a[1], c[2] - a[2]));
      return n;
    });
    const at = new Map<string, number[]>();
    const pk = (v: V3): string => `${Math.round(v[0] * 1e4)},${Math.round(v[1] * 1e4)},${Math.round(v[2] * 1e4)}`;
    P.forEach((tri, i) =>
      tri.forEach((v) => {
        const k = pk(v);
        const l = at.get(k);
        if (l) l.push(i);
        else at.set(k, [i]);
      }),
    );
    const unit = N.map((n) => n.clone().normalize());
    const pos: number[] = [];
    const nrm: number[] = [];
    const uv: number[] = [];
    const uv1: number[] = [];
    const uv2: number[] = [];
    const col: number[] = [];
    const idx: number[] = [];
    const weld = new Map<string, number>();
    P.forEach((tri, i) => {
      const fn = unit[i];
      const box = list[i].box;
      // Box UVs: seen square on from the axis the face faces most, in metres.
      const ax = Math.abs(fn.x) >= Math.abs(fn.y) && Math.abs(fn.x) >= Math.abs(fn.z) ? 0 : Math.abs(fn.y) >= Math.abs(fn.z) ? 1 : 2;
      tri.forEach((v, corner) => {
        const b = box?.[corner] ?? [0, 0, 0, 0];
        const sum = new THREE.Vector3();
        for (const j of at.get(pk(v)) ?? []) if (unit[j].dot(fn) >= cos) sum.add(N[j]);
        if (sum.lengthSq() < 1e-20) sum.copy(fn);
        sum.normalize();
        const u = ax === 0 ? [v[2] * Math.sign(fn.x || 1), v[1]] : ax === 1 ? [v[0], v[2] * Math.sign(fn.y || 1)] : [-v[0] * Math.sign(fn.z || 1), v[1]];
        const c = list[i].col;
        const key = `${pk(v)}|${sum.x.toFixed(3)},${sum.y.toFixed(3)},${sum.z.toFixed(3)}|${u[0].toFixed(4)},${u[1].toFixed(4)}|${c.map((x) => x.toFixed(3)).join(',')}|${b.map((x) => x.toFixed(4)).join(',')}`;
        let k = weld.get(key);
        if (k === undefined) {
          k = pos.length / 3;
          weld.set(key, k);
          pos.push(...v);
          nrm.push(sum.x, sum.y, sum.z);
          uv.push(u[0], -u[1]);
          uv1.push(b[0], b[1]);
          uv2.push(b[2], b[3]);
          col.push(...c);
        }
        idx.push(k);
      });
    });
    count += P.length;
    prims.push({ material: surface, pos: new Float32Array(pos), nrm: new Float32Array(nrm), uv: new Float32Array(uv), uv1: new Float32Array(uv1), uv2: new Float32Array(uv2), col: new Float32Array(col), idx: new Uint32Array(idx) });
  }
  return { prims, count };
}

/** Each surface's material: its settings, coloured by the area-weighted mean of the colours Dead Iron gave it. */
function materialsOf(tris: Tri[]): GlbMaterial[] {
  const sums = new Map<string, { c: V3; a: number }>();
  for (const t of tris) {
    const a = new THREE.Vector3().crossVectors(t.p[1].clone().sub(t.p[0]), t.p[2].clone().sub(t.p[0])).length() / 2;
    let s = sums.get(t.surface);
    if (!s) sums.set(t.surface, (s = { c: [0, 0, 0], a: 0 }));
    s.c = [s.c[0] + t.col[0] * a, s.c[1] + t.col[1] * a, s.c[2] + t.col[2] * a];
    s.a += a;
  }
  return [...sums.entries()].sort().map(([tag, s]) => {
    const S = SURFACES[tag];
    const c: V3 = s.a > 0 ? [s.c[0] / s.a, s.c[1] / s.a, s.c[2] / s.a] : [0.5, 0.5, 0.5];
    return { name: tag, color: c.map((x) => +x.toFixed(4)) as V3, metallic: S.metallic, roughness: S.roughness, alpha: S.alpha };
  });
}

// ------------------------------------------------------------------ one vehicle

interface PartOut {
  id: string;
  label: string;
  group: 'part' | 'shell' | 'fixed' | 'running' | 'fixtures';
  tris: Tri[];
  pivot: THREE.Vector3;
  json: Record<string, unknown>;
}

const r4 = (v: V3): V3 => v.map((x) => +x.toFixed(4)) as V3;
const cm = (v: V3): V3 => {
  // glTF (x left, y up, z forward, m) → Unreal (x forward, y right, z up, cm).
  return r4([v[2] * 100, -v[0] * 100, v[1] * 100]);
};

// --trace: the lines of src/view/truck/*.ts that drew each triangle, for Tools/vehicles/find_baked_copies.py.
const SRC: string[] = [];
(globalThis as Any).__srcId = (stack: string): number => {
  const lines = (stack || '').split('\n').filter((l) => l.includes('/src/view/truck/') && !l.includes('/shapes.ts'));
  const key = (lines[0] || '?').replace(/^.*\/src\/view\/truck\//, '').replace(/[()]/g, '').trim() + (lines[1] ? ' < ' + lines[1].replace(/^.*\/src\/view\/truck\//, '').replace(/[()]/g, '').trim() : '');
  let i = SRC.indexOf(key);
  if (i < 0) { i = SRC.length; SRC.push(key); }
  return i;
};
async function exportKind(kind: string, out: string): Promise<Record<string, unknown>> {
  const trace = process.env.DI_TRACE_OUT;
  if (!trace) return exportKindDrawn(kind, out);
  (globalThis as Any).__trace = [];
  try { return await exportKindDrawn(kind, out); } finally {
    fs.writeFileSync(path.join(trace, kind + '.trace.json'), JSON.stringify({ src: SRC, tris: (globalThis as Any).__trace }));
  }
}
async function exportKindDrawn(kind: string, out: string): Promise<Record<string, unknown>> {
  // Real hooks and eyes, called by Dead Iron's drawing code as transform.ts swaps them in (hooks.ts).
  const { part } = await import('../../src/view/geometry');
  (globalThis as Any).__diUE = {
    steelEye: (at: V3) => steelEye(at, part as Any),
    towHook: (at: V3, scale: number, color: number) => towHook(at, scale, part as Any, color),
  };
  const { placesOf } = await import('../../src/sim/parts');
  const { piecesOf, shellPieces, drawingOf } = await import('../../src/view/partsView');
  const { PAINTS } = await import('../../src/view/pixelPaint');
  const { settle } = await import('../../src/view/settle');
  const { TruckView } = await import('../../src/view/truckView');
  const { SPECS } = await import('../../src/sim/specs');
  const { newTruck, wheelMountsDesign } = await import('../../src/sim/vehicle');
  const spec: Any = SPECS[kind];
  if (!spec) throw new Error(`no such kind ${kind}`);

  // Her view, shut and standing at rest: for her hinged parts as drawn (with their glass), the hinges, the running gear and fittings.
  const view: Any = new TruckView(kind);
  const t: Any = newTruck('truck-1', 0, 0, 0, 'healthy', 0, undefined, kind);
  const rest = wheelMountsDesign(spec).map((m: number[]) => m[1] - spec.wheel.radius);
  for (let i = 0; i < 4; i++) view.update(t, rest, 1);
  view.group.updateMatrixWorld(true);
  const toDesign = view.design.matrixWorld.clone().invert();

  const places = placesOf(kind);
  const { CONFIG } = await import('../../src/config');
  // (The parts Dead Iron leaves off every truck as she comes: the Ranger's canopy hoops and old load.)
  const leftOff: string[] = (CONFIG as Any).parts?.leftOff ?? [];
  const placeMeshes: Map<string, THREE.Mesh> = view.placeMeshes;
  const used = new Set<THREE.Object3D>();
  const parts: PartOut[] = [];

  // The body's pieces that are no place's go to her shell (army paint) or her fixed frame and fittings.
  const d = drawingOf(kind);
  const placeIds = new Set(places.map((p) => p.id));
  const shell = new Set(shellPieces(kind));
  const bodyPieces: { g: THREE.BufferGeometry; owner: string }[] = [];
  for (const p of places) {
    if (placeMeshes.has(p.id) || p.drawn === 'wheel') continue;
    for (const g of piecesOf(kind, p)) bodyPieces.push({ g, owner: p.id });
  }
  for (const g of d.body) {
    const name = g.userData.panel as string | undefined;
    if (name && placeIds.has(name)) continue;
    // (A Ranger's bed end drawn on the kinds that have their own rear: not shown on them.)
    if (name === 'rearEnd' && kind !== 'ranger') continue;
    bodyPieces.push({ g: g.clone(), owner: shell.has(g) ? 'shell' : 'fixed' });
  }
  // Flush faces between the body's pieces settled as Dead Iron settles them.
  settle(bodyPieces.map((b) => b.g));

  const byOwner = new Map<string, Tri[]>();
  const pieceOwner = new Map<number, string>();
  const push = (owner: string, tris: Tri[]): void => {
    for (const t of tris) pieceOwner.set(t.piece, owner);
    const l = byOwner.get(owner);
    if (l) l.push(...tris);
    else byOwner.set(owner, tris);
  };
  // Glass in the body's list: by the drawing's glass colour (surfaceOf).
  for (const b of bodyPieces) push(b.owner, trisOf(b.g, null, PAINTS, false));

  // Hinged parts (doors, bonnet panels, lids, tailgate) as her view draws them, shut, with their panes.
  const hinges = new Map<string, Record<string, unknown>>();
  for (const [id, mesh] of placeMeshes) {
    if (!placeIds.has(id)) continue;
    push(id, meshTris(mesh, toDesign, PAINTS, () => false));
    mesh.traverse((o) => used.add(o));
    const leaf = mesh.parent;
    const root = leaf?.parent;
    const control = [...view.outside, ...view.controls].find((c: Any) => c.root === root);
    if (root && control) {
      const m = toDesign.clone().multiply(root.matrixWorld);
      const at = new THREE.Vector3().setFromMatrixPosition(m);
      const axis = new THREE.Vector3(1, 0, 0).transformDirection(m);
      hinges.set(id, { at: r4(G(at)), axis: r4(g3([axis.x, axis.y, axis.z])), openDeg: +((control.openAngle * 180) / Math.PI).toFixed(1) });
    }
  }
  // Wheels: each a place, drawn by her running gear.
  for (const p of places) if (p.drawn === 'wheel') for (const g of piecesOf(kind, p)) push(p.id, trisOf(g, null, PAINTS, false));

  // Running gear and everything else her view draws that is in none of the above (fan, controls, dials, seats, lamps' glow...).
  const wheelMeshes = new Set<THREE.Object3D>();
  for (const h of view.wheels as THREE.Group[]) h.traverse((o) => wheelMeshes.add(o));
  const running: [string, THREE.Mesh[]][] = [
    ['axle', view.axles],
    ['spring', view.springs],
    ['shaft', view.shafts],
  ];
  const runningOut: { id: string; tris: Tri[] }[] = [];
  for (const [name, list] of running)
    list.forEach((m: THREE.Mesh, i: number) => {
      runningOut.push({ id: `${name}${i}`, tris: meshTris(m, toDesign, PAINTS, () => false) });
      m.traverse((o) => used.add(o));
    });
  if (view.fan) {
    runningOut.push({ id: 'fan', tris: meshTris(view.fan, toDesign, PAINTS, () => false) });
    view.fan.traverse((o: THREE.Object3D) => used.add(o));
  }
  // Her cab's levers (gear stick, range, front axle, diff lock, handbrake, hand throttle, winch, AIR; a tank's
  // steering levers): each drawn on its own about its pivot, its arm upright (Dead Iron's angle 0), so Unreal
  // can turn it as it is worked (the person, 30 Nov 2026: "the levers that I click on should move"). Left out
  // of the fixtures. Where each pivots, about which axes, and its notches go in vehicle.json's `levers`.
  const LEVER_CLASSES: Record<string, string> = { NotchLever: 'notch', GearStick: 'stick', CarHandbrake: 'carHandbrake', SteerLever: 'steer' };
  const leverOut: { id: string; tris: Tri[]; pivot: THREE.Vector3; entry: Record<string, unknown> }[] = [];
  const unseen = (o: Any): boolean => {
    const mat = Array.isArray(o.material) ? o.material[0] : o.material;
    return mat?.side === THREE.DoubleSide || mat?.blending === THREE.AdditiveBlending || !!mat?.map;
  };
  for (const c of view.controls as Any[]) {
    const control = LEVER_CLASSES[c.constructor?.name];
    const arm: THREE.Object3D | undefined = c.arm;
    if (!control || !arm) continue;
    const posed = arm.quaternion.clone();
    arm.quaternion.identity();
    c.root.updateWorldMatrix(true, true);
    const tris = meshTris(arm, toDesign, PAINTS, unseen);
    arm.quaternion.copy(posed);
    c.root.updateWorldMatrix(true, true);
    arm.traverse((o) => used.add(o));
    if (!tris.length) continue;
    const m = toDesign.clone().multiply(c.root.matrixWorld);
    const pivot = new THREE.Vector3().setFromMatrixPosition(m);
    const ax = (i: number): V3 => {
      const v = new THREE.Vector3().setFromMatrixColumn(m, i).normalize();
      return r4(g3([v.x, v.y, v.z]));
    };
    const entry: Record<string, unknown> = { id: c.id, control, axes: { x: ax(0), y: ax(1), z: ax(2) } };
    const C = (CONFIG as Any).controls;
    if (control === 'notch') {
      entry.notches = c.o.notches.map((n: Any) => ({ angle: +n.angle.toFixed(4), value: n.value }));
      if (c.o.home !== undefined) entry.home = c.o.home;
    } else if (control === 'stick') Object.assign(entry, { planeAngle: c.planeAngle, depthAngle: c.depthAngle, forward: spec.gearbox.gears.length - 2 });
    else if (control === 'carHandbrake') Object.assign(entry, { rest: C.carHandbrake.rest, top: C.carHandbrake.top, teeth: C.carHandbrake.teeth });
    else Object.assign(entry, { rest: C.steerLever.rest, back: C.steerLever.back, side: c.side });
    leverOut.push({ id: `lever_${c.id}`, tris, pivot, entry });
  }
  // Her levers worked by hand on her engine (the lift pump's primer, the injection pump's stop lever: Dead
  // Iron's HandLever, view/truck/liveParts.ts) are drawn and turned by Unreal itself (Fix/DIHandLevers), so
  // they are left out of the fixtures (the person, 30 Nov 2026: "when I use the levers in the engine bay the
  // old levers remain in place").
  let handLevers = 0;
  for (const c of [...(view.controls as Any[]), ...((view.outside ?? []) as Any[])]) {
    if (c?.constructor?.name !== 'HandLever' || !c.root) continue;
    c.root.traverse((o: THREE.Object3D) => used.add(o));
    handLevers++;
  }
  if (process.env.DI_UE_VERBOSE) console.log(kind, 'hand levers left out of the fixtures:', handLevers);
  const skipBase = new Set<THREE.Object3D>([view.body, view.glass, view.baked].filter(Boolean));
  const fixtures = meshTris(view.group, toDesign, PAINTS, (o: Any) => {
    if (used.has(o) || wheelMeshes.has(o) || skipBase.has(o) || o.name === 'truckFar') return true;
    const mat = Array.isArray(o.material) ? o.material[0] : o.material;
    // (Lettering on a canvas, glows and see-through grab shapes: drawn, not modelled.)
    if (mat?.side === THREE.DoubleSide || mat?.blending === THREE.AdditiveBlending || mat?.map) return true;
    for (let p: THREE.Object3D | null = o; p; p = p.parent) if (skipBase.has(p) || used.has(p) || p.name === 'truckFar' || wheelMeshes.has(p)) return true;
    return false;
  });
  // Instanced things (a tank's road wheels and track plates): the one shape, and where each copy stands.
  const instanced = new Map<string, Record<string, unknown>>();
  if (view.trackGear) {
    view.trackGear.root.updateWorldMatrix(true, true);
    for (const [name, im] of [['roadWheel', view.trackGear.wheels], ['trackPlate', view.trackGear.plates]] as [string, THREE.InstancedMesh][]) {
      if (!im) continue;
      const base = toDesign.clone().multiply(im.matrixWorld);
      const one = new THREE.Matrix4();
      const flip = new THREE.Matrix4().makeScale(-1, 1, -1);
      const places: number[][] = [];
      for (let i = 0; i < im.count; i++) {
        im.getMatrixAt(i, one);
        const m = flip.clone().multiply(base.clone().multiply(one)).multiply(flip);
        places.push(m.elements.map((x) => +x.toFixed(5)));
      }
      const mat = Array.isArray(im.material) ? im.material[0] : im.material;
      runningOut.push({ id: name, tris: trisOf(im.geometry, null, PAINTS, !!(mat as Any)?.transparent) });
      instanced.set(name, { count: im.count, matrices: places, note: 'column-major 4x4 per copy, glTF frame, about her origin; the mesh is at its own origin' });
    }
  }
  for (const r of runningOut) push(`running:${r.id}`, r.tris);
  // Some kinds' views draw a group of her body again as a mesh of its own (the Drover's tipping
  // cab): a piece of the fixtures whose faces are mostly faces already out is that, and is left out.
  const keyOf = (t: Tri): string => {
    const c = t.p[0].clone().add(t.p[1]).add(t.p[2]).divideScalar(3);
    return `${Math.round(c.x * 200)},${Math.round(c.y * 200)},${Math.round(c.z * 200)}`;
  };
  const done = new Set<string>();
  for (const l of byOwner.values()) for (const t of l) done.add(keyOf(t));
  const fixturePieces = new Map<number, Tri[]>();
  for (const t of fixtures) {
    const l = fixturePieces.get(t.piece);
    if (l) l.push(t);
    else fixturePieces.set(t.piece, [t]);
  }
  let dropped = 0;
  const kept: Tri[] = [];
  for (const l of fixturePieces.values()) {
    const again = l.filter((t) => done.has(keyOf(t))).length;
    if (again > 0.5 * l.length) dropped += l.length;
    else kept.push(...l);
  }
  if (process.env.DI_UE_VERBOSE) console.log(kind, 'fixture triangles drawn twice, left out:', dropped);
  push('fixtures', kept);
  // (Body panels drawn in a lamp's colour: painted, not lenses.)
  for (const [owner, l] of byOwner) for (const c of lampsTold(l)) console.log(kind, owner, 'lamp-coloured panel made paint:', c);

  // ---- z-fighting across the whole assembled vehicle
  const all = [...byOwner.values()].flat();
  const before = fights(all);
  let left = before;
  // (A face pushed back may meet another on the next plane in: a few passes, until none is left.)
  for (let pass = 0; pass < 8 && left.length; pass++) {
    separate(all, left, pass >= 4);
    left = fights(all);
  }
  const describe = (f: Fight): string => {
    const c = [...f.ta][0].p[0];
    return `${pieceOwner.get(f.a)}#${f.a} / ${pieceOwner.get(f.b)}#${f.b} ${(f.area * 1e4).toFixed(1)} cm² n ${r4([f.normal.x, f.normal.y, f.normal.z])} at ${r4([c.x, c.y, c.z])}`;
  };
  if (process.env.DI_UE_VERBOSE) for (const [w, l] of [['found', before], ['left', left]] as const) for (const f of l) console.log(kind, w, describe(f));

  // ---- write
  fs.mkdirSync(path.join(out, 'parts'), { recursive: true });
  const allMaterials = materialsOf(all);
  const assembled: GlbNode[] = [];
  const manifestParts: Record<string, unknown>[] = [];
  let triangles = 0;
  const placeBy = new Map(places.map((p) => [p.id, p]));
  for (const [owner, tris] of [...byOwner.entries()].sort()) {
    if (!tris.length) continue;
    const p = placeBy.get(owner);
    const hinge = hinges.get(owner);
    const box = new THREE.Box3();
    for (const t of tris) for (const v of t.p) box.expandByPoint(v);
    // Pivot: a hinged part's hinge, a wheel's hub, a part's grip; the shell, frame and fixtures at her origin; running gear at its middle.
    let pivot: THREE.Vector3;
    if (hinge) pivot = new THREE.Vector3(...g3(hinge.at as V3));
    else if (p) pivot = new THREE.Vector3(...(p.grip as V3));
    else if (instanced.has(owner.replace('running:', ''))) pivot = new THREE.Vector3();
    else if (owner.startsWith('running:')) pivot = box.getCenter(new THREE.Vector3());
    else pivot = new THREE.Vector3();
    const id = owner.replace('running:', '');
    const file = `parts/${id}.glb`;
    // A load bed is steel, so it rusts and rusts through like the rest of her (the person, 28 Nov 2026;
    // Docs/Condition.md): Dead Iron drew the Ranger's bed floor, bearers, bed sides and tailgate as
    // planks. They become painted body sheet, in the part's own body colour (the load she carries stays wood).
    if (/^(fixed|bedSide|tailgate)/.test(owner)) {
      const painted = tris.filter((t) => t.surface === 'paint');
      const col: V3 = painted.length ? [0, 1, 2].map((i) => painted.reduce((a, t) => a + t.col[i], 0) / painted.length) as V3 : [0.08, 0.093, 0.053];
      for (const t of tris) if (t.surface === 'wood') (t.surface = 'paint'), (t.col = [...col] as V3);
    }
    const { prims, count } = primsOf(tris, pivot);
    triangles += count;
    const mats = materialsOf(tris);
    writeGlb(path.join(out, file), [{ name: id, prims }], mats, { kind, part: id });
    if (!instanced.has(id)) assembled.push({ name: id, translation: G(pivot), prims });
    const surfaces = mats.map((m) => ({ tag: m.name, finish: SURFACES[m.name].finish, paintable: SURFACES[m.name].paintable, color: m.color, metallic: m.metallic, roughness: m.roughness }));
    const entry: Record<string, unknown> = {
      id,
      group: p ? 'part' : owner === 'shell' ? 'shell' : owner === 'fixed' ? 'fixed' : owner === 'fixtures' ? 'fixtures' : 'running',
      label: p?.label ?? { shell: 'Shell (painted body that stays on)', fixed: 'Frame and fixed fittings', fixtures: 'Cab controls, dials and small fittings' }[owner] ?? id,
      file,
      triangles: count,
      pivot: r4(G(pivot)),
      pivotUE: cm(G(pivot)),
      bounds: { min: r4([-box.max.x, box.min.y, -box.max.z]), max: r4([-box.min.x, box.max.y, -box.min.z]) },
      surfaces,
    };
    if (p) {
      Object.assign(entry, {
        fixing: p.fixing,
        drawn: p.drawn,
        mass: p.mass,
        grip: r4(G(new THREE.Vector3(...(p.grip as V3)).sub(pivot))),
        bolts: p.bolts.map((b: V3) => r4(G(new THREE.Vector3(...b).sub(pivot)))),
        on: p.on ?? [],
        under: p.under ?? [],
        open: !!p.open,
        addon: !!p.addon,
      });
      if (p.side !== undefined) entry.side = p.side === 0 ? 'left' : 'right';
      if (p.wheel !== undefined) entry.wheel = p.wheel;
      if (p.eye) entry.eye = r4(G(new THREE.Vector3(...(p.eye as V3)).sub(pivot)));
      if (p.foot !== undefined) entry.foot = p.foot;
    }
    if (hinge) entry.hinge = { axis: hinge.axis, openDeg: hinge.openDeg };
    const inst = instanced.get(id);
    if (inst) entry.instances = inst;
    if (p && leftOff.includes(id)) entry.leftOff = true;
    manifestParts.push(entry);
  }
  // Her levers, upright about their pivots (in the assembled model too, as Dead Iron draws them at angle 0).
  const leversOut: Record<string, unknown>[] = [];
  for (const l of leverOut) {
    const box = new THREE.Box3();
    for (const t of l.tris) for (const v of t.p) box.expandByPoint(v);
    const { prims, count } = primsOf(l.tris, l.pivot);
    const mats = materialsOf(l.tris);
    for (const mm of mats) if (!allMaterials.some((a) => a.name === mm.name)) allMaterials.push(mm);
    const file = `parts/${l.id}.glb`;
    writeGlb(path.join(out, file), [{ name: l.id, prims }], mats, { kind, part: l.id });
    assembled.push({ name: l.id, translation: G(l.pivot), prims });
    leversOut.push({
      ...l.entry,
      mesh: l.id,
      file,
      triangles: count,
      pivot: r4(G(l.pivot)),
      pivotUE: cm(G(l.pivot)),
      bounds: { min: r4([-box.max.x, box.min.y, -box.max.z]), max: r4([-box.min.x, box.max.y, -box.min.z]) },
      surfaces: mats.map((mm) => ({ tag: mm.name, finish: SURFACES[mm.name].finish, paintable: SURFACES[mm.name].paintable, color: mm.color, metallic: mm.metallic, roughness: mm.roughness })),
    });
  }
  writeGlb(path.join(out, `${kind}_assembled.glb`), assembled, allMaterials, { kind });
  const manifest = {
    kind,
    name: spec.name,
    source: 'tartanski-cpu/Dead-Iron @ 64766a9, src/view/truck (drawn in code), exported by Tools/vehicles',
    frame: 'glTF: metres, y up, x left, z forward (the vehicle faces +z). Origin on the ground midway between the axles. pivotUE is the same point in Unreal (cm, x forward, y right, z up).',
    wheels: wheelMountsDesign(spec).map((m: V3) => r4(g3(m))),
    wheelRadius: spec.wheel.radius,
    wheelWidth: spec.wheel.width,
    mass: spec.mass,
    triangles,
    zFighting: { found: before.length, foundArea: +before.reduce((s, f) => s + f.area, 0).toFixed(5), afterFix: left.length, afterFixArea: +left.reduce((s, f) => s + f.area, 0).toFixed(5) },
    parts: manifestParts,
    levers: leversOut,
  };
  fs.writeFileSync(path.join(out, 'vehicle.json'), JSON.stringify(manifest, null, 1) + '\n');
  return { kind, parts: manifestParts.length, triangles, zFighting: manifest.zFighting };
}

it('exports vehicles', async () => {
  stubCanvas();
  const OUT = process.env.DI_UE_OUT;
  if (!OUT) throw new Error('DI_UE_OUT not set');
  const kinds = (process.env.DI_UE_KINDS ?? 'ranger').split(',').filter(Boolean);
  fs.mkdirSync(OUT, { recursive: true });
  fs.writeFileSync(path.join(OUT, 'surfaces.json'), JSON.stringify(SURFACES, null, 1));
  const summary: unknown[] = [];
  for (const kind of kinds) {
    const s = await exportKind(kind, path.join(OUT, kind));
    console.log(JSON.stringify(s));
    summary.push(s);
  }
});

/**
 * Dead Iron's sound settings (CONFIG.audio: how the engine's recordings are crossfaded by revs and
 * load, the starter, the creaks' and hits' sets and levels, the cab's muffling...), for building the
 * MetaSounds from. Written as JSON when DI_UE_AUDIO_OUT is set.
 */
it('exports sound settings', async () => {
  const OUT = process.env.DI_UE_AUDIO_OUT;
  if (!OUT) return;
  const { CONFIG } = await import('../../src/config');
  const audio = (CONFIG as Any).audio;
  fs.mkdirSync(path.dirname(OUT), { recursive: true });
  fs.writeFileSync(OUT, JSON.stringify({ source: 'tartanski-cpu/Dead-Iron @ 64766a9, src/config.ts CONFIG.audio (see its comments there for what each number means)', audio }, null, 1) + '\n');
});
