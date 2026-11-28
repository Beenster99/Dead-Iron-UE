import * as THREE from 'three';
import { CONFIG } from '../config';
import type { Vec3 } from '../core/math';
import { goneMass } from './parts';
import { specOf } from './specs';
import { groundHeight, groundNormal, obstaclesNear, type Obstacle } from './terrain';
import { groundSoftness } from './weather';
import type { Knock, TruckState } from './world';
import { len2, len3 } from '../core/math';

/**
 * DYNAMIC DAMAGE (docs/DAMAGE_PLAN.md, stages DD1 and DD2; CONFIG.damage). Her knocks: where a
 * fall, a roll or a tree has dented her, kept in her state (`TruckState.knocks`) so every player
 * sees the same, and drawn crumpled by her view (view/truck/wreckage.ts `knockDents`).
 *
 * What is modelled: her DAMAGE SKIN (CONFIG.damage.skins, her outline measured from her drawing)
 * is spread with points, each with the way out of her there. Each tick, a point that has just
 * gone into the ground (or a tree or rock) closing on it faster than `threshold` is a HIT. The
 * hits of one tick near each other are one place; each place takes its share of her energy
 * along the hit, less the threshold's (the panel springs back from less), and less again on
 * soft ground, which gives way:
 *
 *   E = ½ · m · share · (v² − v_t²) · (1 − soft · softness),   depth = E / (crush · m in tonnes)
 *
 * The skin only FINDS hits: it pushes nothing, so her handling is exactly as before. The dent's
 * place is the skin point; her view moves it onto her drawn surface along `into`.
 */

interface SkinPoint {
  /** Where (design frame) and the way out of her there (unit). */
  p: THREE.Vector3;
  n: THREE.Vector3;
}
const skins = new Map<string, SkinPoint[]>();

/** Her outline at z: top, half-width, bottom (between the stations, straight lines). */
function stationAt(st: readonly (readonly number[])[], z: number): [number, number, number] {
  if (z <= st[0][0]) return [st[0][1], st[0][2], st[0][3]];
  for (let i = 1; i < st.length; i++) {
    if (z > st[i][0]) continue;
    const a = st[i - 1];
    const b = st[i];
    const u = (z - a[0]) / Math.max(1e-6, b[0] - a[0]);
    return [a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u, a[3] + (b[3] - a[3]) * u];
  }
  const l = st[st.length - 1];
  return [l[1], l[2], l[3]];
}

/** Her damage skin (design frame), made once per kind; empty for a kind with none (the tank). */
export function skinOf(kind: string): SkinPoint[] {
  let out = skins.get(kind);
  if (out) return out;
  out = [];
  const st = CONFIG.damage.skins[kind];
  if (st?.length) {
    const D = CONFIG.damage.spacing;
    const z0 = st[0][0];
    const z1 = st[st.length - 1][0];
    const add = (x: number, y: number, z: number, nx: number, ny: number, nz: number) => out!.push({ p: new THREE.Vector3(x, y, z), n: new THREE.Vector3(nx, ny, nz).normalize() });
    const steps = Math.max(2, Math.round((z1 - z0) / D));
    for (let k = 0; k <= steps; k++) {
      const z = z0 + ((z1 - z0) * k) / steps;
      const [top, h, bottom] = stationAt(st, z);
      // Her top: its two edges (a roll lands on them first), and across it.
      for (const s of [-1, 1]) add(s * h, top, z, s, 1, 0);
      for (let x = -h + D; x < h - D / 2; x += D) add(x, top, z, 0, 1, 0);
      // Her sides, from her bottom up.
      const rows = Math.max(1, Math.round((top - bottom) / D));
      for (let r = 0; r < rows; r++) for (const s of [-1, 1]) add(s * h, bottom + ((top - bottom) * r) / rows, z, s, 0, 0);
    }
    // Her two ends.
    for (const [z, nz] of [[z0, -1], [z1, 1]] as const) {
      const [top, h, bottom] = stationAt(st, z);
      for (let y = bottom; y <= top + 1e-6; y += D) for (let x = -h; x <= h + 1e-6; x += D) add(x, y, z, Math.abs(x) > h - D / 2 ? Math.sign(x) * 0.5 : 0, 0, nz);
    }
  }
  skins.set(kind, out);
  return out;
}

/** What each truck's skin points were last tick: how far into the ground or a tree (m; 0 or less, clear). Kept by the host, not in the state. */
export type SkinMemory = Map<string, Float32Array>;

const q = new THREE.Quaternion();
const qi = new THREE.Quaternion();
const com = new THREE.Vector3();
const wp = new THREE.Vector3();
const wn = new THREE.Vector3();
const vel = new THREE.Vector3();
const w = new THREE.Vector3();
const r = new THREE.Vector3();
const gn: [number, number, number] = [0, 1, 0];
const near: Obstacle[] = [];

interface Hit {
  i: number;
  v: number;
  into: THREE.Vector3;
  world: THREE.Vector3;
}

/**
 * Her knocks this tick (the host, after her steps): new dents put into `t.knocks`, and how hard
 * each place was hit (m/s over the threshold) for the crunch heard. `comOf`: her centre of mass
 * in her design frame (sim/vehicle.ts). `before`: her speed and turning as the tick began: her
 * contact springs are stiff enough to have all but stopped her within the tick, and the speed
 * she hit at is the one she was going before.
 */
export function stepDamage(t: TruckState, memory: SkinMemory, comOf: Vec3, before: { vel: Vec3; angVel: Vec3 } = t): number[] {
  const skin = skinOf(t.spec);
  if (!skin.length || t.carried) return [];
  const D = CONFIG.damage;
  const kept = memory.get(t.id);
  const fresh = !kept || kept.length !== skin.length;
  const last = fresh ? new Float32Array(skin.length) : kept;
  if (fresh) memory.set(t.id, last);
  q.set(t.quat[0], t.quat[1], t.quat[2], t.quat[3]);
  qi.copy(q).invert();
  com.set(comOf[0], comOf[1], comOf[2]);
  vel.set(before.vel[0], before.vel[1], before.vel[2]);
  w.set(before.angVel[0], before.angVel[1], before.angVel[2]);
  obstaclesNear(t.pos[0], t.pos[2], 8, near);
  const hits: Hit[] = [];
  for (let i = 0; i < skin.length; i++) {
    const s = skin[i];
    wp.copy(s.p).sub(com).applyQuaternion(q);
    r.copy(wp);
    wp.add(new THREE.Vector3(t.pos[0], t.pos[1], t.pos[2]));
    // How fast this point of her is going (her speed, and her turning about her centre).
    const pv = new THREE.Vector3().crossVectors(w, r).add(vel);
    // Into the ground?
    const ground = groundHeight(wp.x, wp.z);
    let depth = ground - wp.y;
    let into: THREE.Vector3 | null = null;
    let closing = 0;
    if (depth > 0) {
      groundNormal(wp.x, wp.z, gn);
      closing = -(pv.x * gn[0] + pv.y * gn[1] + pv.z * gn[2]);
      // (The way the ground pushes her panel in: out of the ground.)
      into = new THREE.Vector3(gn[0], gn[1], gn[2]);
    } else if (wp.y - ground < D.treeHeight) {
      // Into a tree or a rock (upright posts: obstaclesNear)?
      for (const o of near) {
        const dx = wp.x - o.x;
        const dz = wp.z - o.z;
        const d = len2(dx, dz);
        if (d >= o.r || d < 1e-6) continue;
        depth = o.r - d;
        closing = -(pv.x * dx + pv.z * dz) / d;
        into = new THREE.Vector3(dx / d, 0, dz / d);
        break;
      }
    }
    const was = last[i];
    last[i] = depth;
    // (Only as it goes in, and not the first tick she is looked at: a truck made on her side is not hit.)
    if (fresh || !into || depth <= 0 || was > 0 || closing <= D.threshold) continue;
    // (Only where the push meets her outside face on: not a point dragged sideways into the ground edge-on.)
    wn.copy(s.n).applyQuaternion(q);
    if (wn.dot(into) > -0.3) continue;
    hits.push({ i, v: closing, into, world: wp.clone() });
  }
  if (!hits.length) return [];
  // The places hit: the hardest first, and every hit within 0.9 m of it the same place.
  hits.sort((a, b) => b.v - a.v);
  const places: Hit[] = [];
  for (const h of hits) if (places.length < D.perTick && !places.some((p) => p.world.distanceTo(h.world) < 0.9)) places.push(h);
  const mass = specOf(t).mass - goneMass(t);
  const out: number[] = [];
  for (const h of places) {
    const soft = groundSoftness(h.world.x, h.world.z);
    const E = 0.5 * mass * (D.share / places.length) * (h.v * h.v - D.threshold * D.threshold) * (1 - D.soft * soft);
    const depth = Math.min(D.deepest, E / (D.crush * (mass / 1000)));
    if (depth < D.least) continue;
    const into = h.into.clone().applyQuaternion(qi);
    addKnock(t, skin[h.i].p, into, depth, h.i);
    out.push(h.v - D.threshold);
  }
  return out;
}

const round = (v: number): number => Math.round(v * 1000) / 1000;

/** A dent put into her knocks: deepening one she has close by, or a new one (at most `most`). */
export function addKnock(t: TruckState, at: THREE.Vector3 | Vec3, into: THREE.Vector3 | Vec3, depth: number, seed: number): void {
  const D = CONFIG.damage;
  const a: Vec3 = Array.isArray(at) ? [at[0], at[1], at[2]] : [at.x, at.y, at.z];
  const n: Vec3 = Array.isArray(into) ? [into[0], into[1], into[2]] : [into.x, into.y, into.z];
  const l = len3(n[0], n[1], n[2]) || 1;
  const radius = (d: number): number => D.radius[0] + (D.radius[1] - D.radius[0]) * Math.min(1, d / D.deepest);
  const list = (t.knocks ??= []);
  const dist = (k: Knock): number => len3(k.at[0] - a[0], k.at[1] - a[1], k.at[2] - a[2]);
  let close = list.find((k) => dist(k) < D.merge);
  if (!close && list.length >= D.most) close = list.reduce((b, k) => (dist(k) < dist(b) ? k : b));
  if (close) {
    // (Deeper, a little wider: a new array, so a joiner's snapshot sees it changed.)
    const deeper = Math.min(D.deepest * 1.5, close.depth + depth * D.deepen);
    const i = list.indexOf(close);
    list[i] = { ...close, depth: round(deeper), r: round(Math.max(close.r, radius(deeper))) };
    return;
  }
  list.push({ at: a.map(round) as Vec3, into: n.map((x) => round(x / l)) as Vec3, r: round(radius(depth)), depth: round(depth), seed: (seed * 7919 + list.length * 104729) % 100000 });
}
