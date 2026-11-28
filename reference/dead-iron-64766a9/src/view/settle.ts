import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * SETTLING FLUSH FACES (owner, 21 Nov 2026: "Z-fighting along the sides where cross beams and
 * the bed intersect").
 *
 * A vehicle is drawn from hundreds of boxes and shapes placed by hand (view/truck/), and many
 * end flush with one another: a channel rail's flanges with its web, a cab wall's end with the
 * side panel, the bed's planks with its sides. Where two faces facing the same way lie on one
 * plane and overlap, the depth buffer cannot tell which is in front, and the picture flickers
 * between them as you move: z-fighting.
 *
 * `settle` finds every such pair in a list of parts (before they are merged into one mesh) and
 * pulls the face with less area on that plane back into its own part by `settle.step` (2 mm),
 * a step more for each bigger face it lies under that has itself gone back, so the bigger
 * face is always in front. Only the vertices on that plane move, so a box stays closed (it is
 * just 2 mm shorter); a part too thin to give that much of its own depth (`settle.most`) is
 * moved back whole instead.
 * The parts are changed in place.
 */
export function settle(parts: THREE.BufferGeometry[]): THREE.BufferGeometry[] {
  // (A part moved back on one plane may meet another on the next: a few passes, until none is left.)
  for (let pass = 0; pass < CONFIG.settle.passes && settleOnce(parts); pass++);
  return parts;
}

/** One pass: whether anything was moved. */
function settleOnce(parts: THREE.BufferGeometry[]): boolean {
  const S = CONFIG.settle;
  interface Face { part: number; n: THREE.Vector3; d: number; a: THREE.Vector3; b: THREE.Vector3; c: THREE.Vector3; area: number; home: number }
  const faces: Face[] = [];
  const e1 = new THREE.Vector3();
  const e2 = new THREE.Vector3();
  // Faces by plane: each in one cell of its normal (to 1/Q) and its plane's distance (to 4 x `plane` m).
  const Q = 8;
  const DC = 4 * S.plane;
  const cellKey = (x: number, y: number, z: number, d: number): number => (((x + 9) * 19 + (y + 9)) * 19 + (z + 9)) * 4e6 + d + 2e6;
  const buckets = new Map<number, number[]>();
  parts.forEach((g, part) => {
    const p = g.attributes.position;
    if (!p) return;
    const idx = g.index;
    const n = idx ? idx.count : p.count;
    for (let i = 0; i + 2 < n; i += 3) {
      const a = new THREE.Vector3().fromBufferAttribute(p, idx ? idx.getX(i) : i);
      const b = new THREE.Vector3().fromBufferAttribute(p, idx ? idx.getX(i + 1) : i + 1);
      const c = new THREE.Vector3().fromBufferAttribute(p, idx ? idx.getX(i + 2) : i + 2);
      const nn = new THREE.Vector3().crossVectors(e1.subVectors(b, a), e2.subVectors(c, a));
      const area = nn.length() / 2;
      if (area < S.minArea) continue;
      nn.normalize();
      const d = nn.dot(a);
      const home = cellKey(Math.round(nn.x * Q), Math.round(nn.y * Q), Math.round(nn.z * Q), Math.round(d / DC));
      const l = buckets.get(home);
      if (l) l.push(faces.length);
      else buckets.set(home, [faces.length]);
      faces.push({ part, n: nn, d, a, b, c, area, home });
    }
  });
  // The cells a face's own plane could share with another's: its own, and the next one along any
  // figure it is near the edge for (normals within 0.9995 differ by up to 0.032 in a component).
  const near = (n: THREE.Vector3, d: number): number[] => {
    const opts = [n.x * Q, n.y * Q, n.z * Q, d / DC].map((v, k) => {
      const r = Math.round(v);
      const off = v - r;
      const edge = k < 3 ? 0.5 - 0.035 * Q : 0.5 - (2 * S.plane) / DC;
      return off > edge ? [r, r + 1] : off < -edge ? [r, r - 1] : [r];
    });
    const out: number[] = [];
    for (const x of opts[0]) for (const y of opts[1]) for (const z of opts[2]) for (const dd of opts[3]) out.push(cellKey(x, y, z, dd));
    return out;
  };
  const onPlane = (f: Face, n: THREE.Vector3, d: number): boolean => f.n.dot(n) > 0.9995 && Math.abs(f.d - d) <= S.plane;
  // Each plane that has a fight: its normal and distance, the pairs of parts fighting on it, and each part's area there.
  interface Plane { n: THREE.Vector3; d: number; area: Map<number, number>; at: Map<number, number>; fights: Set<number> }
  const planes: Plane[] = [];
  const planeOf = new Map<number, Plane>();
  const pairKey = (p: number, q: number): number => (p < q ? p * 65536 + q : q * 65536 + p);
  const u = new THREE.Vector3();
  const w = new THREE.Vector3();
  const to2 = (v: THREE.Vector3): [number, number] => [v.dot(u), v.dot(w)];
  const M = 2 * S.plane;
  for (let i = 0; i < faces.length; i++) {
    const A = faces[i];
    for (const cell of near(A.n, A.d)) {
      const list = buckets.get(cell);
      if (!list) continue;
      for (const j of list) {
        if (j <= i) continue;
        const B = faces[j];
        if (B.part === A.part || !onPlane(B, A.n, A.d)) continue;
        // (A quick look at their extents, give or take the plane's width, before cutting one by the other.)
        if (Math.min(A.a.x, A.b.x, A.c.x) > Math.max(B.a.x, B.b.x, B.c.x) + M || Math.max(A.a.x, A.b.x, A.c.x) < Math.min(B.a.x, B.b.x, B.c.x) - M) continue;
        if (Math.min(A.a.y, A.b.y, A.c.y) > Math.max(B.a.y, B.b.y, B.c.y) + M || Math.max(A.a.y, A.b.y, A.c.y) < Math.min(B.a.y, B.b.y, B.c.y) - M) continue;
        if (Math.min(A.a.z, A.b.z, A.c.z) > Math.max(B.a.z, B.b.z, B.c.z) + M || Math.max(A.a.z, A.b.z, A.c.z) < Math.min(B.a.z, B.b.z, B.c.z) - M) continue;
        u.crossVectors(A.n, Math.abs(A.n.x) < 0.9 ? X : Y).normalize();
        w.crossVectors(A.n, u);
        if (overlap([to2(A.a), to2(A.b), to2(A.c)], [to2(B.a), to2(B.b), to2(B.c)]) < S.minOverlap) continue;
        let plane = planeOf.get(i) ?? planeOf.get(j);
        // (The same plane may have been found already by another pair.)
        plane ??= planes.find((q) => q.n.dot(A.n) > 0.9995 && Math.abs(q.d - A.d) <= S.plane);
        if (!plane) planes.push((plane = { n: A.n, d: A.d, area: new Map(), at: new Map(), fights: new Set() }));
        planeOf.set(i, plane);
        planeOf.set(j, plane);
        plane.fights.add(pairKey(A.part, B.part));
      }
    }
  }
  if (!planes.length) return false;
  // Each fighting part's area on each plane (all its faces there, not only those in the fight), and where its face is (area-weighted).
  for (const plane of planes) {
    const involved = new Set<number>();
    for (const f of plane.fights) involved.add(Math.floor(f / 65536)).add(f % 65536);
    for (const cell of near(plane.n, plane.d)) {
      for (const k of buckets.get(cell) ?? []) {
        const f = faces[k];
        // (Twice as far either side: the plane stands for faces found within `plane` of each other, in a chain.)
        if (!involved.has(f.part) || f.n.dot(plane.n) <= 0.9995 || Math.abs(f.d - plane.d) > 2 * S.plane) continue;
        plane.area.set(f.part, (plane.area.get(f.part) ?? 0) + f.area);
        plane.at.set(f.part, (plane.at.get(f.part) ?? 0) + f.area * f.d);
      }
    }
  }
  const v = new THREE.Vector3();
  for (const plane of planes) {
    // The biggest stays; each smaller one goes back a step behind the deepest of the bigger ones it overlaps.
    const order = [...plane.area.entries()].sort((p, q) => q[1] - p[1] || p[0] - q[0]).map(([p]) => p);
    const level = new Map<number, number>();
    for (const part of order) {
      let l = 0;
      for (const [other, at] of level) if (plane.fights.has(pairKey(part, other))) l = Math.max(l, at + 1);
      level.set(part, l);
    }
    const where = (part: number): number => plane.at.get(part)! / plane.area.get(part)!;
    const top = where(order[0]);
    for (const [part, l] of level) {
      if (!l) continue;
      const pos = parts[part].attributes.position as THREE.BufferAttribute;
      const mine = where(part);
      // How deep the part is behind its face (a part too thin to give the step is moved back whole).
      let depth = 0;
      for (let k = 0; k < pos.count; k++) depth = Math.max(depth, mine - v.fromBufferAttribute(pos, k).dot(plane.n));
      // (To `step` a level behind the biggest face: a face already a little behind it goes only the rest of the way.)
      const back = S.step * l - (top - mine);
      if (back <= 0) continue;
      const whole = depth * S.most < back;
      for (let k = 0; k < pos.count; k++) {
        v.fromBufferAttribute(pos, k);
        if (!whole && Math.abs(v.dot(plane.n) - mine) > S.plane) continue;
        v.addScaledVector(plane.n, -back);
        pos.setXYZ(k, v.x, v.y, v.z);
      }
      pos.needsUpdate = true;
    }
  }
  return true;
}

const X = new THREE.Vector3(1, 0, 0);
const Y = new THREE.Vector3(0, 1, 0);

/** The area two triangles in one plane share (2D; either winding). */
function overlap(p: [number, number][], q: [number, number][]): number {
  if (signed(p) < 0) p.reverse();
  if (signed(q) < 0) q.reverse();
  let out = p;
  for (let i = 0; i < q.length && out.length; i++) {
    const A = q[i];
    const B = q[(i + 1) % q.length];
    const inside = (P: [number, number]) => (B[0] - A[0]) * (P[1] - A[1]) - (B[1] - A[1]) * (P[0] - A[0]) >= -1e-12;
    const inp = out;
    out = [];
    for (let j = 0; j < inp.length; j++) {
      const P = inp[j];
      const R = inp[(j + 1) % inp.length];
      const pin = inside(P);
      if (pin) out.push(P);
      if (pin !== inside(R)) {
        const d1x = R[0] - P[0];
        const d1y = R[1] - P[1];
        const d2x = B[0] - A[0];
        const d2y = B[1] - A[1];
        const den = d1x * d2y - d1y * d2x;
        if (Math.abs(den) > 1e-15) {
          const t = ((A[0] - P[0]) * d2y - (A[1] - P[1]) * d2x) / den;
          out.push([P[0] + d1x * t, P[1] + d1y * t]);
        }
      }
    }
  }
  return out.length > 2 ? Math.abs(signed(out)) : 0;
}
function signed(poly: [number, number][]): number {
  let s = 0;
  for (let i = 0; i < poly.length; i++) {
    const a = poly[i];
    const b = poly[(i + 1) % poly.length];
    s += a[0] * b[1] - b[0] * a[1];
  }
  return s / 2;
}
