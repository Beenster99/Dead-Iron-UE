import * as THREE from 'three';
import { CONFIG } from '../../config';
import type { Decay, Knock } from '../../sim/world';
import { latticeOf, softField } from '../../sim/softBody';
import { specOf } from '../../sim/specs';
import { len3 } from '../../core/math';

/**
 * WRECKAGE (owner, 12 Nov 2026: "I was expecting wrecked / abandoned trucks"): what years of
 * standing, and the knocks before them, have done to her shape. Drawn only, dealt from her
 * decay record's seed, so every player sees the same wreck. It works on ANY vehicle's drawing
 * (her parts are all drawn in her design frame's numbers), so a new kind is wrecked without
 * naming anything:
 *
 *   - DENTS: a few places on her bodywork pushed in, more and deeper the older she is: a dint
 *     in a door, a crumpled wing corner, a caved-in roof. Each is a smooth hollow pressed into
 *     everything within its reach, along the way into her at that spot. Every point is moved
 *     by where it is alone, so parts that meet stay met (no cracks open), and a panel keeps its
 *     thickness.
 *   - GLASS: panes gone, and what is left grimed over.
 *
 * Nothing here changes the model: she drives as her decay record says (sim/decay.ts).
 */
export interface Dent {
  /** Where (design frame), the way into her there (unit), how far across (m) and how deep (m). */
  at: THREE.Vector3;
  into: THREE.Vector3;
  r: number;
  depth: number;
  /** A crushed floor (dynamic damage): full depth over this share of its radius squared, falling to nothing at its edge. Absent: a smooth hollow. */
  flat?: number;
}

/**
 * Each truck's dents, by her id, as her view has dealt them (renovation step R5): a part that came
 * off her keeps hers, pressed where it sat on her, on whichever truck it goes onto or wherever it
 * lies (they are in her design frame, which every vehicle drawn the same shares).
 */
export const DENTS = new Map<string, Dent[]>();

/** A small repeatable random stream (the same one sim/decay.ts uses). */
function stream(seed: number): () => number {
  let s = (Math.abs(Math.floor(seed)) % 2147483646) + 1;
  return () => ((s = (s * 16807) % 2147483647) - 1) / 2147483646;
}

/**
 * Her dents, dealt from her decay over her body as drawn (`body`: her merged body, with its
 * normals). Each is put on a point of her outer skin facing out to one side, her front, her
 * back or up, chosen at random, and pressed in against that facing.
 */
export function dealDents(d: Decay, body: THREE.BufferGeometry): Dent[] {
  const W = CONFIG.decay.wreck;
  const r = stream(d.seed * 7 + 13);
  const pos = body.getAttribute('position') as THREE.BufferAttribute | undefined;
  const nor = body.getAttribute('normal') as THREE.BufferAttribute | undefined;
  if (!pos || !nor || !pos.count) return [];
  body.computeBoundingBox();
  const box = body.boundingBox!;
  const low = box.min.y + (box.max.y - box.min.y) * 0.22;
  const count = Math.round(W.dents[0] + (W.dents[1] - W.dents[0]) * d.age);
  const faces = [new THREE.Vector3(1, 0, 0), new THREE.Vector3(-1, 0, 0), new THREE.Vector3(1, 0, 0), new THREE.Vector3(-1, 0, 0), new THREE.Vector3(0, 0, -1), new THREE.Vector3(0, 0, 1), new THREE.Vector3(0, 1, 0)];
  const out: Dent[] = [];
  const p = new THREE.Vector3();
  const n = new THREE.Vector3();
  // Her outside, looked at from each way: in squares `CELL` m across, how far out she reaches
  // there (so a dent goes on her skin where it is, not on an inner panel that faces the same way).
  const CELL = 0.25;
  const outer = new Map<string, Map<string, number>>();
  const across = (f: THREE.Vector3, v: THREE.Vector3): [number, number, number] => (f.x ? [v.y, v.z, v.x * f.x] : f.z ? [v.x, v.y, v.z * f.z] : [v.x, v.z, v.y]);
  const outerOf = (f: THREE.Vector3): Map<string, number> => {
    const key = `${f.x},${f.y},${f.z}`;
    let m = outer.get(key);
    if (m) return m;
    m = new Map();
    for (let i = 0; i < pos.count; i++) {
      p.fromBufferAttribute(pos, i);
      const [a, b, c] = across(f, p);
      const cell = `${Math.round(a / CELL)},${Math.round(b / CELL)}`;
      if (c > (m.get(cell) ?? -Infinity)) m.set(cell, c);
    }
    outer.set(key, m);
    return m;
  };
  for (let k = 0; k < count; k++) {
    const face = faces[Math.floor(r() * faces.length)];
    // A point of her skin that faces that way, above her frame rails (tried a few times).
    for (let tries = 0; tries < 60; tries++) {
      const i = Math.floor(r() * pos.count);
      p.fromBufferAttribute(pos, i);
      n.fromBufferAttribute(nor, i);
      if (p.y < low || n.dot(face) < 0.75) continue;
      // (On her outside there, not some inner panel facing the same way.)
      const [a, b, c] = across(face, p);
      if ((outerOf(face).get(`${Math.round(a / CELL)},${Math.round(b / CELL)}`) ?? c) - c > W.skin) continue;
      out.push({ at: p.clone(), into: face.clone().negate(), r: W.radius[0] + (W.radius[1] - W.radius[0]) * r(), depth: (W.depth[0] + (W.depth[1] - W.depth[0]) * r()) * (0.45 + 0.55 * d.age) });
      break;
    }
  }
  return out;
}

/**
 * Presses the dents into a geometry. `toLocal`: from the design frame into the geometry's own
 * (for a door or panel hung on its hinge), or null if it is drawn in the design frame itself.
 * `fine`: cut her panels finer where the dents reach first (not for her far shape, seen too far
 * off for it).
 */
export function pressDents(g0: THREE.BufferGeometry, dents: Dent[], toLocal: THREE.Matrix4 | null = null, scaleOf: ((d: Dent) => number) | null = null, fine = true): THREE.BufferGeometry {
  if (!g0.getAttribute('position') || !dents.length) return g0;
  // (Each as deep as it still is: beaten out by the hammer and dolly, run 3 S2, `scaleOf`.)
  const local = dents.map((dn) => {
    const depth = scaleOf ? dn.depth * scaleOf(dn) : dn.depth;
    if (!toLocal) return { ...dn, depth };
    const at = dn.at.clone().applyMatrix4(toLocal);
    const into = dn.into.clone().transformDirection(toLocal);
    return { ...dn, at, into, depth };
  });
  // Her panels are a few big flat faces with points only at their corners: where a dent reaches,
  // they are cut into small triangles first, so it has points to press.
  const g = fine ? refine(g0, local) : g0;
  const pos = g.getAttribute('position') as THREE.BufferAttribute;
  // (Each point is tried only against the dents whose reach takes in its square of a coarse
  // grid: a battered truck has a couple of hundred, her body sixty thousand points.)
  const G = 0.5;
  const cell = (x: number, y: number, z: number): string => `${Math.floor(x / G)},${Math.floor(y / G)},${Math.floor(z / G)}`;
  const grid = new Map<string, typeof local>();
  for (const dn of local) {
    for (let i = Math.floor((dn.at.x - dn.r) / G); i <= Math.floor((dn.at.x + dn.r) / G); i++)
      for (let j = Math.floor((dn.at.y - dn.r) / G); j <= Math.floor((dn.at.y + dn.r) / G); j++)
        for (let k = Math.floor((dn.at.z - dn.r) / G); k <= Math.floor((dn.at.z + dn.r) / G); k++) {
          const key = `${i},${j},${k}`;
          const l = grid.get(key);
          if (l) l.push(dn);
          else grid.set(key, [dn]);
        }
  }
  const p = new THREE.Vector3();
  const q0 = new THREE.Vector3();
  for (let i = 0; i < pos.count; i++) {
    p.fromBufferAttribute(pos, i);
    const near = grid.get(cell(p.x, p.y, p.z));
    if (!near) continue;
    // (Every dent is reckoned from where the point was, so the order they are pressed in does not matter.)
    q0.copy(p);
    let moved = false;
    for (const dn of near) {
      const q = q0.distanceToSquared(dn.at) / (dn.r * dn.r);
      if (q >= 1) continue;
      // A smooth hollow: deepest in the middle, nothing at its edge; a crushed one flat-floored.
      const f = dn.flat ?? 0;
      const u = q <= f ? 0 : (q - f) / (1 - f);
      const w = (1 - u) * (1 - u);
      p.addScaledVector(dn.into, dn.depth * w);
      moved = true;
    }
    if (moved) pos.setXYZ(i, p.x, p.y, p.z);
  }
  pos.needsUpdate = true;
  // (Its facings again, if it has them: a part for her far shape has had them taken off, and must match the rest.)
  if (g.getAttribute('normal')) g.computeVertexNormals();
  g.computeBoundingSphere();
  return g;
}

/** Each soft-bodied kind's nodes in a grid of cells as wide as a node's reach on her drawing (numeric keys: this is looked up for every point of her). */
const softGrids = new Map<string, { R: number; cells: Map<number, number[]> }>();
const cellKey = (i: number, j: number, k: number): number => ((i + 512) * 1024 + (j + 512)) * 1024 + (k + 512);

/**
 * Her shell's bend as a field over space (design frame): at any point, the nodes' changes within
 * `reach` spacings, each weighed by how near (falling smoothly to nothing at the reach), over all
 * the nodes there, moved or not, so a bend blends into the straight sheet round it. Null: not bent.
 */
function softFieldAt(kind: string, soft: readonly number[] | undefined): ((x: number, y: number, z: number, out: number[]) => boolean) | null {
  const lat = latticeOf(kind);
  const field = softField(kind, soft);
  if (!lat || !field) return null;
  let G = softGrids.get(kind);
  if (!G) {
    const S = specOf({ spec: kind }).soft;
    const R = (S?.spacing ?? 0.14) * (S?.reach ?? 1.8);
    const cells = new Map<number, number[]>();
    for (let i = 0; i < lat.n; i++) {
      const key = cellKey(Math.floor(lat.orig[3 * i] / R), Math.floor(lat.orig[3 * i + 1] / R), Math.floor(lat.orig[3 * i + 2] / R));
      const l = cells.get(key);
      if (l) l.push(i);
      else cells.set(key, [i]);
    }
    softGrids.set(kind, (G = { R, cells }));
  }
  const { R, cells } = G;
  // (The cells with a moved node in them: a point with none near is not moved, found at once.)
  const moved = new Set<number>();
  for (let i = 0; i < lat.n; i++)
    if (field[3 * i] || field[3 * i + 1] || field[3 * i + 2]) moved.add(cellKey(Math.floor(lat.orig[3 * i] / R), Math.floor(lat.orig[3 * i + 1] / R), Math.floor(lat.orig[3 * i + 2] / R)));
  const R2 = R * R;
  const O = lat.orig;
  return (x, y, z, out) => {
    out[0] = out[1] = out[2] = 0;
    const cx = Math.floor(x / R), cy = Math.floor(y / R), cz = Math.floor(z / R);
    let near = false;
    for (let a = -1; a <= 1 && !near; a++) for (let b = -1; b <= 1 && !near; b++) for (let c = -1; c <= 1 && !near; c++) if (moved.has(cellKey(cx + a, cy + b, cz + c))) near = true;
    if (!near) return false;
    let sw = 0, mx = 0, my = 0, mz = 0;
    for (let a = -1; a <= 1; a++)
      for (let b = -1; b <= 1; b++)
        for (let c = -1; c <= 1; c++) {
          const list = cells.get(cellKey(cx + a, cy + b, cz + c));
          if (!list) continue;
          for (const i of list) {
            const dx = x - O[3 * i], dy = y - O[3 * i + 1], dz = z - O[3 * i + 2];
            const q = (dx * dx + dy * dy + dz * dz) / R2;
            if (q >= 1) continue;
            const w = (1 - q) * (1 - q);
            sw += w;
            mx += w * field[3 * i];
            my += w * field[3 * i + 1];
            mz += w * field[3 * i + 2];
          }
        }
    if (sw <= 0) return false;
    out[0] = mx / sw;
    out[1] = my / sw;
    out[2] = mz / sw;
    return out[0] !== 0 || out[1] !== 0 || out[2] !== 0;
  };
}

/**
 * A soft-bodied kind's shape as her shell is bent (sim/softBody.ts, `TruckState.soft`): every
 * point of the geometry moved by her bend there (`softFieldAt`). Her faces are cut finer first,
 * but only where the bend CURVES across them: a triangle is halved across the edge whose middle
 * would lie furthest (more than `CONFIG.damage.look.softTol` m) from the straight line between
 * its ends once bent, again and again down to `softEdge` m. A panel pushed in evenly stays as it
 * was drawn; a crease is cut fine. (Cut wherever anything moved, a Scout after a long roll went
 * from 16,000 points to 223,000 and took most of a second: the stall the owner felt getting out
 * on the Quest.) Two faces sharing an edge cut it at the same middle for the same reason, so no
 * crack opens between them. `toLocal`: from the design frame into the geometry's own (a hinged
 * panel), or null.
 */
export function pressSoft(g0: THREE.BufferGeometry, kind: string, soft: readonly number[] | undefined, toLocal: THREE.Matrix4 | null = null, fine = true): THREE.BufferGeometry {
  const run = pressSoftSteps(g0, kind, soft, toLocal, fine);
  for (;;) {
    const r = run.next();
    if (r.done) return r.value;
  }
}

/**
 * `pressSoft` a little at a time: a generator that stops every so often (`yield`) and returns the
 * shape when done, so her view can do it over several frames (`TruckView`, `look.budget` ms a
 * frame) and never stall one. (After a long roll, done at once, it was the stall the owner felt
 * on getting out on the Quest.)
 */
export function* pressSoftSteps(g0: THREE.BufferGeometry, kind: string, soft: readonly number[] | undefined, toLocal: THREE.Matrix4 | null = null, fine = true): Generator<void, THREE.BufferGeometry> {
  const at = softFieldAt(kind, soft);
  if (!at || !g0.getAttribute('position')) return g0;
  const toDesign = toLocal ? toLocal.clone().invert() : null;
  const rot = toLocal ? new THREE.Matrix3().setFromMatrix4(toLocal) : null;
  const p = new THREE.Vector3();
  const d = new THREE.Vector3();
  const out = [0, 0, 0];
  // The bend at a point of the geometry, in the geometry's own frame.
  const bendAt = (x: number, y: number, z: number, into: THREE.Vector3): boolean => {
    p.set(x, y, z);
    if (toDesign) p.applyMatrix4(toDesign);
    if (!at(p.x, p.y, p.z, out)) {
      into.set(0, 0, 0);
      return false;
    }
    into.set(out[0], out[1], out[2]);
    if (rot) into.applyMatrix3(rot);
    return true;
  };
  const g = fine ? yield* refineBend(g0, bendAt) : g0;
  const pos = g.getAttribute('position') as THREE.BufferAttribute;
  let moved = false;
  for (let v = 0; v < pos.count; v++) {
    if ((v & 1023) === 1023) yield;
    if (!bendAt(pos.getX(v), pos.getY(v), pos.getZ(v), d)) continue;
    pos.setXYZ(v, pos.getX(v) + d.x, pos.getY(v) + d.y, pos.getZ(v) + d.z);
    moved = true;
  }
  if (!moved) return g;
  pos.needsUpdate = true;
  yield;
  if (g.getAttribute('normal')) g.computeVertexNormals();
  yield;
  g.computeBoundingSphere();
  return g;
}

/**
 * A shape cut finer where a bend curves across it (`pressSoft`): each triangle halved across the
 * edge whose middle, bent, would be furthest from the middle of its bent ends, while that is more
 * than `softTol` and the edge longer than `softEdge`; every attribute shared out between the
 * pieces as `refine` does. Returns the shape as it was if nothing needed cutting.
 */
function* refineBend(g: THREE.BufferGeometry, bendAt: (x: number, y: number, z: number, into: THREE.Vector3) => boolean): Generator<void, THREE.BufferGeometry> {
  const L = CONFIG.damage.look;
  const tol = L.softTol;
  const least = L.softEdge;
  const src = g.index ? g.toNonIndexed() : g;
  const pos = src.getAttribute('position') as THREE.BufferAttribute;
  const names = Object.keys(src.attributes).filter((n) => n !== 'normal');
  const attrs = names.map((n) => src.getAttribute(n) as THREE.BufferAttribute);
  const size = attrs.map((a) => a.itemSize);
  const S = size.reduce((a, b) => a + b, 0);
  const P = names.slice(0, names.indexOf('position')).reduce((o, _, k) => o + size[k], 0);
  const scratch: number[] = [];
  // (Each corner's bend, kept beside it: 3 numbers after its S.)
  const W = S + 3;
  const out: number[][] = names.map(() => []);
  const bv = new THREE.Vector3();
  let looked = 0;
  const withBend = (at: number): void => {
    looked++;
    bendAt(scratch[at + P], scratch[at + P + 1], scratch[at + P + 2], bv);
    scratch[at + S] = bv.x;
    scratch[at + S + 1] = bv.y;
    scratch[at + S + 2] = bv.z;
  };
  const corner = (i: number): number => {
    const at = scratch.length;
    attrs.forEach((a, k) => {
      for (let c = 0; c < size[k]; c++) scratch.push(a.array[i * size[k] + c] as number);
    });
    scratch.push(0, 0, 0);
    withBend(at);
    return at;
  };
  const mid = (a: number, b: number): number => {
    const at = scratch.length;
    for (let c = 0; c < S; c++) scratch.push((scratch[a + c] + scratch[b + c]) / 2);
    scratch.push(0, 0, 0);
    withBend(at);
    return at;
  };
  // How far the middle of a-b, bent, lies off the middle of its bent ends (m); and the edge's length.
  const off = (a: number, b: number, m: number): number =>
    len3(scratch[m + S] - (scratch[a + S] + scratch[b + S]) / 2, scratch[m + S + 1] - (scratch[a + S + 1] + scratch[b + S + 1]) / 2, scratch[m + S + 2] - (scratch[a + S + 2] + scratch[b + S + 2]) / 2);
  const len = (a: number, b: number): number => len3(scratch[a + P] - scratch[b + P], scratch[a + P + 1] - scratch[b + P + 1], scratch[a + P + 2] - scratch[b + P + 2]);
  const emit = (a: number, b: number, c: number): void => {
    for (const v of [a, b, c]) {
      let o = v;
      for (let k = 0; k < size.length; k++) for (let j = 0; j < size[k]; j++) out[k].push(scratch[o++]);
    }
  };
  void W;
  let cut = false;
  const still = (v: number): boolean => scratch[v + S] === 0 && scratch[v + S + 1] === 0 && scratch[v + S + 2] === 0;
  const split = function* (a: number, b: number, c: number, depth: number): Generator<void, void> {
    // (A pause every so many bends worked out: one face may be cut many times over.)
    if (looked > 256) {
      looked = 0;
      yield;
    }
    // (Nothing bent at any corner nor at the middle of the longest edge: left whole, quickly.)
    let best = -1;
    let worst: number = tol;
    let ends: [number, number, number] = [a, b, c];
    const mark = scratch.length;
    let mm = -1;
    for (const [u, v, w] of [[a, b, c], [b, c, a], [c, a, b]] as [number, number, number][]) {
      if (len(u, v) <= least) continue;
      const m = mid(u, v);
      const e = off(u, v, m);
      if (e > worst) {
        worst = e;
        best = m;
        mm = m;
        ends = [u, v, w];
      }
    }
    if (best < 0 || depth > 14 || (still(a) && still(b) && still(c) && worst <= tol)) {
      scratch.length = mark;
      emit(a, b, c);
      return;
    }
    cut = true;
    const [u, v, w] = ends;
    yield* split(u, mm, w, depth + 1);
    yield* split(mm, v, w, depth + 1);
  };
  for (let i = 0; i + 2 < pos.count; i += 3) {
    scratch.length = 0;
    yield* split(corner(i), corner(i + 1), corner(i + 2), 0);
  }
  if (!cut) return src;
  yield;
  const r = new THREE.BufferGeometry();
  for (let k = 0; k < names.length; k++) {
    r.setAttribute(names[k], new THREE.BufferAttribute(new Float32Array(out[k]), size[k], attrs[k].normalized));
    yield;
  }
  if (src.getAttribute('normal')) r.setAttribute('normal', new THREE.BufferAttribute(new Float32Array(out[names.indexOf('position')].length), 3));
  r.userData = { ...g.userData };
  return r;
}

/**
 * A shape cut finer where dents reach (`CONFIG.damage.look.edge`: the longest edge left there):
 * each triangle within a dent's reach cut in two across its longest edge, again and again, its corners' every
 * attribute (paint, its picture's place) shared out between them. A triangle outside every
 * dent's reach is left whole; a dent moves nothing at its own edge, so where a cut triangle
 * meets a whole one nothing opens. Returns the shape as it was if no dent reaches it.
 */
function refine(g: THREE.BufferGeometry, dents: readonly { at: THREE.Vector3; into: THREE.Vector3; r: number }[]): THREE.BufferGeometry {
  const src = g.index ? g.toNonIndexed() : g;
  const pos = src.getAttribute('position') as THREE.BufferAttribute;
  const names = Object.keys(src.attributes).filter((n) => n !== 'normal');
  const attrs = names.map((n) => src.getAttribute(n) as THREE.BufferAttribute);
  const size = attrs.map((a) => a.itemSize);
  // (A corner is every attribute's values one after another, `S` numbers, in a scratch list.)
  const S = size.reduce((a, b) => a + b, 0);
  const P = names.slice(0, names.indexOf('position')).reduce((o, _, k) => o + size[k], 0);
  const E = CONFIG.damage.look.edge;
  const scratch: number[] = [];
  const out: number[][] = names.map(() => []);
  const corner = (i: number): number => {
    const at = scratch.length;
    attrs.forEach((a, k) => {
      for (let c = 0; c < size[k]; c++) scratch.push(a.array[i * size[k] + c] as number);
    });
    return at;
  };
  const mid = (a: number, b: number): number => {
    const at = scratch.length;
    for (let c = 0; c < S; c++) scratch.push((scratch[a + c] + scratch[b + c]) / 2);
    return at;
  };
  const emit = (a: number, b: number, c: number): void => {
    for (const v of [a, b, c]) {
      let o = v;
      for (let k = 0; k < size.length; k++) for (let j = 0; j < size[k]; j++) out[k].push(scratch[o++]);
    }
  };
  const X = (v: number) => scratch[v + P];
  const Y = (v: number) => scratch[v + P + 1];
  const Z = (v: number) => scratch[v + P + 2];
  const len = (a: number, b: number): number => len3(X(a) - X(b), Y(a) - Y(b), Z(a) - Z(b));
  // (The finest edge any of these dents reaching this triangle asks for; 0 for none. Only a face
  // a dent pushes face on needs cutting: one edge-on to it only slides along itself.)
  type D = (typeof dents)[number];
  const reaching = (a: number, b: number, c: number, from: readonly D[]): D[] => {
    const cx = (X(a) + X(b) + X(c)) / 3;
    const cy = (Y(a) + Y(b) + Y(c)) / 3;
    const cz = (Z(a) + Z(b) + Z(c)) / 3;
    const rad = Math.max(len3(X(a) - cx, Y(a) - cy, Z(a) - cz), len3(X(b) - cx, Y(b) - cy, Z(b) - cz), len3(X(c) - cx, Y(c) - cy, Z(c) - cz));
    const ux = X(b) - X(a), uy = Y(b) - Y(a), uz = Z(b) - Z(a);
    const vx = X(c) - X(a), vy = Y(c) - Y(a), vz = Z(c) - Z(a);
    const nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    const nl = len3(nx, ny, nz) || 1;
    return from.filter((d) => {
      const dx = cx - d.at.x, dy = cy - d.at.y, dz = cz - d.at.z;
      return dx * dx + dy * dy + dz * dz < (d.r + rad) * (d.r + rad) && Math.abs((nx * d.into.x + ny * d.into.y + nz * d.into.z) / nl) >= 0.4;
    });
  };
  const edgeOf = (ds: readonly D[]): number => ds.reduce((e, d) => Math.min(e, Math.min(E[1], Math.max(E[0], d.r / 3))), Infinity);
  let cut = false;
  // (Each piece is cut in two across its longest edge, again only while a dent still reaches it
  // and that edge is longer than the dent asks: a long rail is cut fine only where the dent is,
  // and a long thin face is not cut into slivers.)
  const split = (a: number, b: number, c: number, near: readonly D[], depth: number): void => {
    const ds = reaching(a, b, c, near);
    const ab = len(a, b);
    const bc = len(b, c);
    const ca = len(c, a);
    const most = Math.max(ab, bc, ca);
    if (!ds.length || depth > 18 || most <= edgeOf(ds)) return emit(a, b, c);
    cut = true;
    // (Turned so the longest edge is a-b.)
    if (bc === most) [a, b, c] = [b, c, a];
    else if (ca === most) [a, b, c] = [c, a, b];
    const m = mid(a, b);
    split(a, m, c, ds, depth + 1);
    split(m, b, c, ds, depth + 1);
  };
  for (let i = 0; i + 2 < pos.count; i += 3) {
    scratch.length = 0;
    split(corner(i), corner(i + 1), corner(i + 2), dents, 0);
  }
  if (!cut) return src;
  const r = new THREE.BufferGeometry();
  names.forEach((n, k) => r.setAttribute(n, new THREE.BufferAttribute(new Float32Array(out[k]), size[k], attrs[k].normalized)));
  if (src.getAttribute('normal')) r.setAttribute('normal', new THREE.BufferAttribute(new Float32Array((out[names.indexOf('position')].length)), 3));
  r.userData = { ...g.userData };
  return r;
}

/**
 * Her KNOCKS (sim/damage.ts) as dents, crumpled (CONFIG.damage.look): each knock's place moved
 * onto her drawn skin (`onSkin`: from outside her along the way in, to the first of her it
 * meets), a hollow there, and over it a few smaller hollows and bulges scattered from its own
 * number, so a panel looks buckled rather than spooned; a wide one has a crushed, flat floor.
 */
export function knockDents(knocks: readonly Knock[], onSkin: (at: THREE.Vector3, into: THREE.Vector3) => THREE.Vector3): Dent[] {
  const L = CONFIG.damage.look;
  const out: Dent[] = [];
  const t1 = new THREE.Vector3();
  const t2 = new THREE.Vector3();
  for (const k of knocks) {
    const into = new THREE.Vector3(...k.into).normalize();
    const at = onSkin(new THREE.Vector3(...k.at), into);
    out.push({ at, into, r: k.r, depth: k.depth, ...(k.r >= L.crushFrom ? { flat: L.crushFlat } : {}) });
    // Across the panel there: two ways at right angles to the way in.
    t1.crossVectors(into, Math.abs(into.y) < 0.9 ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(1, 0, 0)).normalize();
    t2.crossVectors(into, t1);
    const r = stream(k.seed + 1);
    const n = Math.round(L.crumple[0] + (L.crumple[1] - L.crumple[0]) * Math.min(1, k.depth / CONFIG.damage.deepest));
    for (let i = 0; i < n; i++) {
      const a = r() * Math.PI * 2;
      const d = Math.sqrt(r()) * 0.75 * k.r;
      const sub = k.r * (L.sub[0] + (L.sub[1] - L.sub[0]) * r());
      const deep = k.depth * (L.subDepth[0] + (L.subDepth[1] - L.subDepth[0]) * r());
      out.push({ at: at.clone().addScaledVector(t1, Math.cos(a) * d).addScaledVector(t2, Math.sin(a) * d), into: into.clone(), r: sub, depth: r() < L.bulge ? -0.6 * deep : deep });
    }
  }
  return out;
}

/** Which of her panes of glass are gone (by their place in the list), dealt from her decay. */
export function goneGlass(d: Decay, panes: number): Set<number> {
  const W = CONFIG.decay.wreck;
  const r = stream(d.seed * 3 + 101);
  const chance = Math.max(0, (d.age - W.glassFrom) / (1 - W.glassFrom)) * W.glassMost;
  const out = new Set<number>();
  for (let i = 0; i < panes; i++) if (r() < chance) out.add(i);
  return out;
}
