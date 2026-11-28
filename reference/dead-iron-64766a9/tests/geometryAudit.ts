/**
 * The geometry audit (owner, 21 Nov 2026: "a thorough check of geometry and a cleanup of all
 * vehicles"). Builds a kind's drawing, `TruckView`, in Node and looks for three things:
 *
 * - **Z-fighting**: two faces facing the same way on one plane (within `PLANE` m) that overlap,
 *   so the depth buffer cannot tell which is in front and the picture flickers between them.
 *   Only overlaps that can be SEEN count: from just off the overlap, rays along its normal and
 *   tilted round it; one that leaves her (or goes `SEE` m) means it is in sight. Her bonnet and
 *   doors are opened for that, so the engine bay and the cab are looked at too.
 * - **A tyre through her bodywork**: each tyre as a cylinder (her wheel's radius and width) at
 *   rest, at the drawn bump stop (`TruckView.update` keeps a wheel `WING.gap` under her wings),
 *   and at full lock both ways, against every part of her that is not running gear.
 * - **A button covered**: the outside buttons (winch boxes, a crane's, a trailer's, the cab
 *   tilt) and the cab's: a ray out of the button's face must not meet her within `CLEAR` m.
 *
 * Node has no canvas: `stubCanvas()` stands in one that draws nothing (the labels and dials are
 * drawn on canvases; the shapes are all that is looked at here).
 */
import * as THREE from 'three';

/** Two faces this near one plane (m) fight in the depth buffer at a distance. */
export const PLANE = 0.0015;
/** An overlap smaller than this is not counted (m²: 1 cm²). */
export const MIN_AREA = 1e-4;
/** How far a ray from an overlap must get to count as seeing it (m). */
export const SEE = 1.5;
/** How far out of a button's face must be clear (m). */
export const CLEAR = 0.25;
/** A tyre this deep into a part counts as through it (m). */
export const DEEP = 0.006;

export function stubCanvas(): void {
  const P: unknown = new Proxy(function () {}, {
    get: (_t, k) => (k === 'width' || k === 'height' ? 64 : k === Symbol.toPrimitive ? () => 0 : k === 'then' ? undefined : P),
    apply: () => P,
    set: () => true,
  });
  (globalThis as unknown as { document: unknown }).document ??= { createElement: () => ({ width: 0, height: 0, style: {}, getContext: () => P }) };
}

type V = [number, number, number];
type Tri = [V, V, V];
interface Part { name: string; box: [V, V]; tris: Tri[]; running?: boolean; glass?: boolean; label?: boolean }
export interface Fight { area: number; off: number; at: V; n: V; a: string; b: string; aBox: [V, V]; bBox: [V, V]; seen: number }
export interface WheelHit { part: string; box: [V, V]; wheel: number; pose: string; depth: number; at: V }
export interface Covered { control: string; at: V; dist: number; by: string; hitAt: V }
export interface Audit { kind: string; parts: number; fights: Fight[]; wheels: WheelHit[]; covered: Covered[] }

const sub = (a: V, b: V): V => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const cross = (a: V, b: V): V => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const dot = (a: V, b: V): number => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const len = (a: V): number => Math.hypot(a[0], a[1], a[2]);
const r3 = (v: number[]): V => v.map((x) => +x.toFixed(3)) as V;

function trisOf(geo: THREE.BufferGeometry, m: THREE.Matrix4 | null): Tri[] {
  const p = geo.attributes.position;
  const idx = geo.index;
  const n = idx ? idx.count : p.count;
  const v = new THREE.Vector3();
  const pts: V[] = [];
  for (let i = 0; i < p.count; i++) {
    v.fromBufferAttribute(p, i);
    if (m) v.applyMatrix4(m);
    pts.push([v.x, v.y, v.z]);
  }
  const out: Tri[] = [];
  for (let i = 0; i + 2 < n; i += 3) out.push([pts[idx ? idx.getX(i) : i], pts[idx ? idx.getX(i + 1) : i + 1], pts[idx ? idx.getX(i + 2) : i + 2]]);
  return out;
}

/** A convex polygon cut by another (2D). */
function clip(subject: [number, number][], clipper: [number, number][]): [number, number][] {
  let out = subject;
  for (let i = 0; i < clipper.length && out.length; i++) {
    const A = clipper[i];
    const B = clipper[(i + 1) % clipper.length];
    const inside = (P: [number, number]) => (B[0] - A[0]) * (P[1] - A[1]) - (B[1] - A[1]) * (P[0] - A[0]) >= -1e-12;
    const inp = out;
    out = [];
    for (let j = 0; j < inp.length; j++) {
      const P = inp[j];
      const Q = inp[(j + 1) % inp.length];
      const pi = inside(P);
      if (pi) out.push(P);
      if (pi !== inside(Q)) {
        const d1 = [Q[0] - P[0], Q[1] - P[1]];
        const d2 = [B[0] - A[0], B[1] - A[1]];
        const den = d1[0] * d2[1] - d1[1] * d2[0];
        if (Math.abs(den) > 1e-15) {
          const t = ((A[0] - P[0]) * d2[1] - (A[1] - P[1]) * d2[0]) / den;
          out.push([P[0] + d1[0] * t, P[1] + d1[1] * t]);
        }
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
  return s / 2;
};

// eslint-disable-next-line @typescript-eslint/no-explicit-any
type Any = any;

export async function audit(kind: string): Promise<Audit> {
  stubCanvas();
  const { TruckView } = await import('../src/view/truckView');
  const { SPECS } = await import('../src/sim/specs');
  const { newTruck, wheelMountsDesign } = await import('../src/sim/vehicle');
  const { PAINTS } = await import('../src/view/pixelPaint');
  const view: Any = new TruckView(kind);
  const spec = SPECS[kind];
  const t: Any = newTruck('truck-1', 0, 0, 0, 'healthy', 0, undefined, kind);
  const mounts = wheelMountsDesign(spec);
  const R = spec.wheel.radius;
  const rest = mounts.map((m) => m[1] - R);
  // (Open: her bonnet, doors, tailgate and lockers stood open, each panel swung right round at
  // once: they swing on the clock in the game.)
  const pose = (open: boolean, lens = rest): void => {
    t.bonnet = [open, open];
    t.doors = [open, open];
    t.gate = open;
    t.lockers = (spec.lockers ?? []).map(() => open);
    t.parts.locker = open;
    for (let i = 0; i < 4; i++) view.update(t, lens, 1);
    for (const c of [...view.outside, ...view.controls]) {
      if (!('openAngle' in c)) continue;
      c.angle = open ? 1 : 0;
      c.last = performance.now() / 1000;
      c.sync(t);
    }
    view.group.updateMatrixWorld(true);
  };
  pose(false);
  const toDesign = view.design.matrixWorld.clone().invert();

  // ---- her parts: the body's one by one (as they are made, before they are merged), then every other mesh as drawn ----
  const parts: Part[] = [];
  const boxOf = (g: THREE.BufferGeometry, m?: THREE.Matrix4): [V, V] => {
    g.computeBoundingBox();
    const b = g.boundingBox!.clone();
    if (m) b.applyMatrix4(m);
    return [r3(b.min.toArray()), r3(b.max.toArray())];
  };
  const bodyGeos: THREE.BufferGeometry[] = view.bodyParts(new Set(), false);
  bodyGeos.forEach((g, i) => {
    const paint = g.attributes.paint ? (PAINTS[g.attributes.paint.getX(0) - 1] ?? 'none') : 'none';
    parts.push({ name: `body#${i}${g.userData.panel ? `(${g.userData.panel})` : ''} ${paint}`, box: boxOf(g), tris: trisOf(g, null) });
  });
  const wheelMeshes = new Set<THREE.Object3D>();
  for (const h of view.wheels as THREE.Group[]) h.traverse((o) => (o as THREE.Mesh).isMesh && wheelMeshes.add(o));
  const running = new Set<THREE.Object3D>([...view.axles, ...view.springs, ...view.shafts]);
  if (view.trackGear) view.trackGear.root.traverse((o: THREE.Object3D) => (o as THREE.Mesh).isMesh && running.add(o));
  const shown = (o: THREE.Object3D): boolean => {
    for (let p: THREE.Object3D | null = o; p; p = p.parent) if (!p.visible) return false;
    return true;
  };
  view.group.traverse((o: Any) => {
    // (Not the invisible grab shapes round small controls: Control.grabShape.)
    if (!o.isMesh || o === view.body || o.name === 'truckFar' || o.isInstancedMesh || !shown(o) || wheelMeshes.has(o) || o.material?.visible === false) return;
    const g = o.geometry as THREE.BufferGeometry;
    if (!g.attributes.position) return;
    const m = toDesign.clone().multiply(o.matrixWorld);
    const chain: string[] = [];
    for (let p = o; p && p !== view.group; p = p.parent) if (p.name) chain.push(p.name);
    const mat = Array.isArray(o.material) ? o.material[0] : o.material;
    if (!chain.length) chain.push(`Mesh#${(mat?.color?.getHexString?.() ?? '')}/${g.attributes.position.count}`);
    parts.push({ name: `mesh:${chain.join('<')}${running.has(o) ? '[running]' : ''}${mat?.transparent ? '[glass]' : ''}`, box: boxOf(g, m), tris: trisOf(g, m), running: running.has(o), glass: !!mat?.transparent, label: mat?.side === THREE.DoubleSide });
  });

  // ---- z-fighting ----
  interface F { pi: number; tr: Tri; n: V; d: number; area: number }
  const all: F[] = [];
  parts.forEach((p, pi) => {
    if (p.glass) return;
    for (const tr of p.tris) {
      const n = cross(sub(tr[1], tr[0]), sub(tr[2], tr[0]));
      const L = len(n);
      if (L < 1e-8) continue;
      const nn: V = [n[0] / L, n[1] / L, n[2] / L];
      all.push({ pi, tr, n: nn, d: dot(nn, tr[0]), area: L / 2 });
    }
  });
  const Q = 20;
  const D = 0.004;
  const key = (a: number, b: number, c: number, d: number) => `${a},${b},${c},${d}`;
  const buckets = new Map<string, number[]>();
  all.forEach((f, i) => {
    const k = key(Math.round(f.n[0] * Q), Math.round(f.n[1] * Q), Math.round(f.n[2] * Q), Math.round(f.d / D));
    let l = buckets.get(k);
    if (!l) buckets.set(k, (l = []));
    l.push(i);
  });
  const pairs = new Map<string, { a: number; b: number; area: number; off: number; samples: { p: V; n: V; ov: number }[] }>();
  for (let i = 0; i < all.length; i++) {
    const A = all[i];
    const kn = [Math.round(A.n[0] * Q), Math.round(A.n[1] * Q), Math.round(A.n[2] * Q), Math.round(A.d / D)];
    const seen = new Set<number>();
    for (let dx = -1; dx <= 1; dx++) for (let dy = -1; dy <= 1; dy++) for (let dz = -1; dz <= 1; dz++) for (let dd = -1; dd <= 1; dd++) {
      const list = buckets.get(key(kn[0] + dx, kn[1] + dy, kn[2] + dz, kn[3] + dd));
      if (!list) continue;
      for (const j of list) {
        if (j <= i || seen.has(j)) continue;
        seen.add(j);
        const B = all[j];
        if (dot(A.n, B.n) < 0.9995 || Math.abs(A.d - B.d) > PLANE) continue;
        if (parts[A.pi].running && parts[B.pi].running) continue;
        const u = cross(A.n, Math.abs(A.n[0]) < 0.9 ? [1, 0, 0] : [0, 1, 0]);
        const ul = len(u);
        u[0] /= ul; u[1] /= ul; u[2] /= ul;
        const w = cross(A.n, u);
        const to2 = (P: V): [number, number] => [dot(P, u), dot(P, w)];
        let pA = A.tr.map(to2);
        let pB = B.tr.map(to2);
        if (area2(pA) < 0) pA = pA.reverse();
        if (area2(pB) < 0) pB = pB.reverse();
        const cp = clip(pA, pB);
        const ov = Math.abs(area2(cp));
        if (ov < 2e-6) continue;
        const c2 = cp.reduce((s, q) => [s[0] + q[0] / cp.length, s[1] + q[1] / cp.length], [0, 0]);
        const c3: V = [A.n[0] * A.d + u[0] * c2[0] + w[0] * c2[1], A.n[1] * A.d + u[1] * c2[0] + w[1] * c2[1], A.n[2] * A.d + u[2] * c2[0] + w[2] * c2[1]];
        const a = Math.min(A.pi, B.pi);
        const b = Math.max(A.pi, B.pi);
        const k = `${a}|${b}`;
        let f = pairs.get(k);
        if (!f) pairs.set(k, (f = { a, b, area: 0, off: Math.abs(A.d - B.d), samples: [] }));
        f.area += ov;
        f.samples.push({ p: c3, n: A.n, ov });
      }
    }
  }
  // Seen? With her bonnet and doors open.
  pose(true);
  const solid: THREE.Object3D[] = [];
  view.group.traverse((o: Any) => {
    if (o.isMesh && shown(o) && o.name !== 'truckFar' && !o.material?.transparent && o.material?.visible !== false) solid.push(o);
  });
  const rc = new THREE.Raycaster();
  const M = view.design.matrixWorld;
  const tilts = [[0, 0], [1, 0], [-1, 0], [0, 1], [0, -1], [0.7, 0.7], [-0.7, 0.7], [0.7, -0.7], [-0.7, -0.7]];
  const seenFrom = (p: V, n: V): number => {
    const P = new THREE.Vector3(...p).applyMatrix4(M);
    const N = new THREE.Vector3(...n).transformDirection(M);
    const T1 = new THREE.Vector3().crossVectors(N, Math.abs(N.y) < 0.9 ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(1, 0, 0)).normalize();
    const T2 = new THREE.Vector3().crossVectors(N, T1);
    let free = 0;
    for (const [a, b] of tilts) {
      const d = N.clone().multiplyScalar(a || b ? 0.8 : 1).addScaledVector(T1, a).addScaledVector(T2, b).normalize();
      rc.set(P.clone().addScaledVector(N, 0.002), d);
      rc.far = SEE;
      if (!rc.intersectObjects(solid, false).length) free++;
    }
    return free;
  };
  const fights: Fight[] = [];
  for (const f of pairs.values()) {
    if (f.area < MIN_AREA) continue;
    f.samples.sort((x, y) => y.ov - x.ov);
    let seen = 0;
    let at = f.samples[0].p;
    let n = f.samples[0].n;
    for (const s of f.samples.slice(0, 8)) {
      const k = seenFrom(s.p, s.n);
      if (k > seen) [seen, at, n] = [k, s.p, s.n];
    }
    if (seen) fights.push({ area: f.area, off: f.off, at: r3(at), n: r3(n), a: parts[f.a].name, b: parts[f.b].name, aBox: parts[f.a].box, bBox: parts[f.b].box, seen });
  }
  fights.sort((x, y) => y.area - x.area);
  pose(false);

  // ---- wheels ----
  const wheels: WheelHit[] = [];
  if (!spec.track) {
    const max = (spec.steering.maxDeg * Math.PI) / 180;
    const W = spec.wheel.width;
    const bump = mounts.map(() => 0);
    const poses: [string, number[], number][] = [['rest', rest, 0], ['bump', bump, 0], ['lockL', rest, -1], ['lockR', rest, 1], ['bumpLockL', bump, -1], ['bumpLockR', bump, 1]];
    const best = new Map<string, WheelHit>();
    const v = new THREE.Vector3();
    for (const [name, lens, steer] of poses) {
      for (const w of t.wheels) w.steer = 0;
      if (steer) t.wheels[0].steer = t.wheels[1].steer = steer * max;
      pose(false, lens);
      (view.wheels as THREE.Group[]).forEach((h, wi) => {
        const inv = toDesign.clone().multiply(h.matrixWorld).invert();
        parts.forEach((p, pi) => {
          if (p.running || p.glass || p.label) return;
          let worst = 0;
          let at: V | null = null;
          for (const tr of p.tris) {
            const e1 = sub(tr[1], tr[0]);
            const e2 = sub(tr[2], tr[0]);
            const steps = Math.min(14, Math.max(1, Math.ceil(Math.max(len(e1), len(e2)) / 0.025)));
            for (let a = 0; a <= steps; a++) for (let b = 0; a + b <= steps; b++) {
              const P: V = [tr[0][0] + (e1[0] * a + e2[0] * b) / steps, tr[0][1] + (e1[1] * a + e2[1] * b) / steps, tr[0][2] + (e1[2] * a + e2[2] * b) / steps];
              v.set(...P).applyMatrix4(inv);
              if (Math.abs(v.x) > W / 2 - 0.004) continue;
              const depth = R - Math.hypot(v.y, v.z);
              if (depth > worst) [worst, at] = [depth, P];
            }
          }
          if (worst > DEEP && at) {
            const k = `${pi}|${wi}`;
            const prev = best.get(k);
            if (!prev || prev.depth < worst) best.set(k, { part: p.name, box: p.box, wheel: wi, pose: name, depth: worst, at: r3(at) });
          }
        });
      });
    }
    for (const w of t.wheels) w.steer = 0;
    wheels.push(...[...best.values()].sort((a, b) => b.depth - a.depth));
  }
  pose(false);

  // ---- buttons ----
  const covered: Covered[] = [];
  const solidShut: THREE.Object3D[] = [];
  view.group.traverse((o: Any) => {
    if (o.isMesh && shown(o) && o.name !== 'truckFar' && !o.material?.transparent && o.material?.visible !== false && o.material?.side !== THREE.DoubleSide) solidShut.push(o);
  });
  // (Both faces of everything count: a button buried inside her shell sees only its back faces.)
  const sides = new Map<THREE.Material, THREE.Side>();
  for (const o of solidShut as THREE.Mesh[]) for (const m of [o.material].flat()) if (!sides.has(m)) [sides.set(m, m.side), (m.side = THREE.DoubleSide)];
  for (const c of [...view.outside, ...view.controls]) {
    if (c.constructor.name !== 'Button' && c.constructor.name !== 'Toggle') continue;
    const own = new Set<THREE.Object3D>();
    c.root.traverse((o: THREE.Object3D) => own.add(o));
    const p = new THREE.Vector3();
    c.root.getWorldPosition(p);
    const q = new THREE.Quaternion();
    c.root.getWorldQuaternion(q);
    const face = new THREE.Vector3(0, 1, 0).applyQuaternion(q);
    rc.set(p.clone().addScaledVector(face, 0.01), face);
    rc.far = CLEAR;
    let hit = rc.intersectObjects(solidShut, false).find((h) => !own.has(h.object));
    // An outside button must also be in sight of someone standing a metre off it, eyes at 1.6 m:
    // straight in front, or a little to either side (one of the three is enough).
    if (!hit && view.outside.includes(c)) {
      const flat = new THREE.Vector3(face.x, 0, face.z);
      if (flat.lengthSq() > 0.01) {
        flat.normalize();
        const side = new THREE.Vector3(-flat.z, 0, flat.x);
        const ground = view.design.matrixWorld.elements[13];
        const blocked = [-0.5, 0, 0.5].map((k) => {
          const eye = p.clone().addScaledVector(flat, 1).addScaledVector(side, k);
          eye.y = ground + 1.6;
          const d = eye.clone().sub(p);
          rc.set(p.clone().addScaledVector(face, 0.01), d.clone().normalize());
          rc.far = d.length();
          return rc.intersectObjects(solidShut, false).find((h) => !own.has(h.object));
        });
        if (blocked.every(Boolean)) hit = blocked[1];
      }
    }
    if (hit) {
      const chain: string[] = [];
      for (let o: THREE.Object3D | null = hit.object; o && o !== view.group; o = o.parent) if (o.name) chain.push(o.name);
      covered.push({ control: c.id, at: r3(p.clone().applyMatrix4(toDesign).toArray()), dist: +hit.distance.toFixed(3), by: chain.join('<') || 'Mesh', hitAt: r3(hit.point.clone().applyMatrix4(toDesign).toArray()) });
    }
  }
  for (const [m, side] of sides) m.side = side;
  return { kind, parts: parts.length, fights, wheels, covered };
}

/** One line a finding, for reading. */
export function describe(a: Audit): string[] {
  const f = (b: [V, V]) => b.map((v) => v.map((x) => x.toFixed(2)).join(',')).join('→');
  return [
    `=== ${a.kind}: ${a.parts} parts; ${a.fights.length} fights seen; ${a.wheels.length} tyres through; ${a.covered.length} buttons covered`,
    ...a.fights.map((z) => `Z ${(z.area * 1e4).toFixed(1)}cm² seen${z.seen} off${(z.off * 1000).toFixed(1)}mm @${z.at.join(',')} n${z.n.join(',')} | ${z.a} ${f(z.aBox)} | ${z.b} ${f(z.bBox)}`),
    ...a.wheels.map((w) => `W wheel${w.wheel} ${w.pose} ${(w.depth * 1000).toFixed(0)}mm @${w.at.join(',')} ${w.part} ${f(w.box)}`),
    ...a.covered.map((c) => `B ${c.control} @${c.at.join(',')} covered at ${c.dist} m by ${c.by} @${c.hitAt.join(',')}`),
  ];
}
