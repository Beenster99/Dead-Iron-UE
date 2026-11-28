/**
 * WHERE RUST IS DEEPEST (change set 271; owner, 27 Nov 2026: "the holes are kind of square").
 *
 * One smooth field over every truck's design frame, 0..1, lowest where the rust has eaten
 * deepest: a coarse noise (patches a hand or two across, where the wet has sat) with a finer one
 * over it (their ragged edges and the pin holes beside them). A part's metal is
 *   rusted THROUGH where the field is under `holeCut(holes)`: a hole, to be welded or filled;
 *   THICK rust (scale, flaking) where it is under `thickCut(...)`: the wire brush barely touches
 *     it, the grinder takes it off.
 * Each cut is chosen so that its share of the surface is what the part's condition says
 * (`cutFor`), so an old wreck has more and bigger holes than a tired one, in the same places:
 * as rust grows, the holes open out from the deepest patches.
 *
 * The rules (sim/restore.ts: which cells are holes, which are thick) and the drawing (the paint
 * shader, `RUST_GLSL`, view/pixelPaint.ts) work out the SAME field from the same integer hash, so
 * what you see is what the tools find. Nothing in it is random at run time.
 */
import { CONFIG } from '../config';

/** A whole-number hash of a lattice point, 0..1 (the same in the shader: `rustHash`). */
function hash(i: number, j: number, k: number): number {
  let h = Math.imul((i + 4096) | 0, 0x8da6b343) ^ Math.imul((j + 4096) | 0, 0xd8163841) ^ Math.imul((k + 4096) | 0, 0xcb1ab31f);
  h = Math.imul(h ^ (h >>> 13), 0x2c1b3c6d);
  h ^= h >>> 16;
  return (h >>> 0) / 4294967296;
}

/** Value noise: a number at each whole point, blended smoothly between them. */
function noise(x: number, y: number, z: number): number {
  const i = Math.floor(x);
  const j = Math.floor(y);
  const k = Math.floor(z);
  let u = x - i;
  let v = y - j;
  let w = z - k;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  w = w * w * (3 - 2 * w);
  const a = hash(i, j, k) + (hash(i + 1, j, k) - hash(i, j, k)) * u;
  const b = hash(i, j + 1, k) + (hash(i + 1, j + 1, k) - hash(i, j + 1, k)) * u;
  const c = hash(i, j, k + 1) + (hash(i + 1, j, k + 1) - hash(i, j, k + 1)) * u;
  const d = hash(i, j + 1, k + 1) + (hash(i + 1, j + 1, k + 1) - hash(i, j + 1, k + 1)) * u;
  const ab = a + (b - a) * v;
  const cd = c + (d - c) * v;
  return ab + (cd - ab) * w;
}

/** The field at a point of her design frame (m). */
export function rustField(x: number, y: number, z: number): number {
  const F = CONFIG.restore.field;
  // (The fine noise is moved off the coarse one's lattice, so their whole points never line up into squares.)
  return F.coarse * noise(x * F.coarseScale, y * F.coarseScale, z * F.coarseScale) + (1 - F.coarse) * noise(x * F.fineScale + 17.3, y * F.fineScale + 5.1, z * F.fineScale + 11.7);
}

/**
 * WHERE RUST STARTS (change set 297; owner, 28 Nov 2026: "where paint is typically thin, or where
 * two bits of metal come together"). On an old truck rust is not scattered: it starts where paint
 * is thin and where water sits, and creeps out from there under the paint:
 *   - every EDGE of a panel, and where two panels meet: paint pulls thin over a sharp edge as it
 *     dries, and a seam or lap holds water in its crack (crevice rust);
 *   - the BOTTOM of an upright panel (door, wing, tub side, bulkhead): water runs down and sits
 *     along the lower lip and in the fold of its hem;
 *   - LOW on her (sills, the lower body, round the wheels): spray, mud and road salt.
 * `rustProne` says how much of that is true at a point, 0..1, from her drawing's `rustBox`
 * (view/geometry.ts: each piece's own distances to its edges, along its two largest ways) and
 * the point's height in her design frame. The field is lowered there (`rustAt`), so surface rust,
 * thick scale and holes all start there first and spread inward as she ages, holes deepest.
 * `box` is [lo along A, hi along A, lo along B (+100 for a lying piece), hi along B]; all 0: unknown.
 */
export function rustProne(b0: number, b1: number, b2: number, b3: number, y: number): number {
  const E = CONFIG.restore.prone;
  const low = 1 - smooth(E.lowFrom, E.lowTo, y);
  let p = low * E.low;
  if (b0 + b1 > 1e-4) {
    const lying = b2 > 50;
    const loB = lying ? b2 - 100 : b2;
    const e = Math.min(b0, b1, loB, b3);
    const edge = (1 - smooth(0, E.edge, e)) * E.edgeWeight;
    const bottom = lying ? 0 : (1 - smooth(0, E.bottom, b0)) * E.bottomWeight;
    p += Math.max(edge, bottom);
  }
  return Math.min(1, p);
}
function smooth(a: number, b: number, x: number): number {
  const t = Math.min(1, Math.max(0, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
}
/** The field where rust has started, at a point of her design frame with its `rustProne`. */
export function rustAt(x: number, y: number, z: number, prone: number): number {
  return rustField(x, y, z) + CONFIG.restore.prone.strength * (CONFIG.restore.prone.mean - prone);
}

/** The same field in GLSL (WebGL 2: whole-number arithmetic wraps as `Math.imul` does). */
export function rustGlsl(): string {
  const F = CONFIG.restore.field;
  const E = CONFIG.restore.prone;
  const f = (n: number): string => (Number.isInteger(n) ? `${n}.0` : `${n}`);
  return `
float rustHash(ivec3 c) {
  uvec3 u = uvec3(c + 4096);
  uint h = (u.x * 0x8da6b343u) ^ (u.y * 0xd8163841u) ^ (u.z * 0xcb1ab31fu);
  h = (h ^ (h >> 13u)) * 0x2c1b3c6du;
  h ^= h >> 16u;
  return float(h) / 4294967296.0;
}
float rustNoise(vec3 p) {
  vec3 fl = floor(p);
  ivec3 i = ivec3(fl);
  vec3 f = p - fl;
  f = f * f * (3.0 - 2.0 * f);
  float a = mix(rustHash(i), rustHash(i + ivec3(1, 0, 0)), f.x);
  float b = mix(rustHash(i + ivec3(0, 1, 0)), rustHash(i + ivec3(1, 1, 0)), f.x);
  float c = mix(rustHash(i + ivec3(0, 0, 1)), rustHash(i + ivec3(1, 0, 1)), f.x);
  float d = mix(rustHash(i + ivec3(0, 1, 1)), rustHash(i + ivec3(1, 1, 1)), f.x);
  return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);
}
float rustField(vec3 p) {
  return ${f(F.coarse)} * rustNoise(p * ${f(F.coarseScale)}) + ${f(1 - F.coarse)} * rustNoise(p * ${f(F.fineScale)} + vec3(17.3, 5.1, 11.7));
}
float rustProne(vec4 b, float y) {
  float p = (1.0 - smoothstep(${f(E.lowFrom)}, ${f(E.lowTo)}, y)) * ${f(E.low)};
  if (b.x + b.y > 1e-4) {
    bool lying = b.z > 50.0;
    float loB = lying ? b.z - 100.0 : b.z;
    float e = min(min(b.x, b.y), min(loB, b.w));
    float edge = (1.0 - smoothstep(0.0, ${f(E.edge)}, e)) * ${f(E.edgeWeight)};
    float bottom = lying ? 0.0 : (1.0 - smoothstep(0.0, ${f(E.bottom)}, b.x)) * ${f(E.bottomWeight)};
    p += max(edge, bottom);
  }
  return min(1.0, p);
}
float rustStart(vec3 p, vec4 b) {
  return rustField(p) + ${f(E.strength)} * (${f(E.mean)} - rustProne(b, p.y));
}
`;
}

/**
 * The field's value under which `share` of a surface lies (0..1), from a table worked out once
 * from many points of the field (the same on every machine: a fixed stream of points).
 */
let table: Float64Array | null = null;
export function cutFor(share: number): number {
  if (!(share > 0)) return -1;
  if (!table) {
    const n = 40000;
    const vals = new Float64Array(n);
    let s = 12345;
    const r = (): number => ((s = (Math.imul(s, 1103515245) + 12345) >>> 0) / 4294967296) * 6 - 3;
    for (let i = 0; i < n; i++) vals[i] = rustField(r(), r(), r());
    vals.sort();
    table = new Float64Array(101);
    for (let i = 0; i <= 100; i++) table[i] = vals[Math.min(n - 1, Math.floor((i / 100) * (n - 1)))];
  }
  const x = Math.min(1, share) * 100;
  const i = Math.min(99, Math.floor(x));
  return table[i] + (table[i + 1] - table[i]) * (x - i);
}

/**
 * The cut under which the paint has gone to SURFACE RUST (bloom), by how rusty a part is (`rust`
 * 0..1, as `PartLook.rust` or its age): none on a sound one; spreading out from where rust starts
 * as it ages. -1 none.
 */
export function bloomCut(rust: number): number {
  const B = CONFIG.restore.prone.bloom;
  const share = B.most * Math.max(0, Math.min(1, (rust - B.from) / (1 - B.from)));
  return share > 0 ? cutFor(share) : -1;
}

/** The cut under which a part is rusted through, from how far it is (`holes` 0..1): -1 none. */
export function holeCut(holes: number): number {
  return holes > 0 ? cutFor(holes * CONFIG.restore.holeShare) : -1;
}

/**
 * The cut under which its rust is thick scale (the grinder's work): round every hole, and more of
 * it the rustier it is (`rust` 0..1): -1 none.
 */
export function thickCut(rust: number, holes: number): number {
  const T = CONFIG.restore.thick;
  const share = holes * CONFIG.restore.holeShare + T.share * Math.max(0, (rust - T.from) / (1 - T.from));
  return share > 0 ? cutFor(Math.min(T.most, share)) : -1;
}
