import * as THREE from 'three';
import { CONFIG } from '../config';
import type { EntityId } from '../core/ids';
import type { Vec3 } from '../core/math';
import { specOf } from './specs';
import { groundHeight } from './terrain';
import { designToWorld, kitOf, velocityAt } from './vehicle';
import type { KitPiece, TruckState, WorldState } from './world';
import { len3 } from '../core/math';

/**
 * THE LIFTING BAG (CONFIG.kit.bag; owner, 21 Nov 2026: "an airbag that you can put under [a
 * scout] when it's on its side ... use the exhaust"). An exhaust jack: a rubberised bag laid flat
 * under a truck, blown up by a running engine's exhaust through its hose.
 *
 * What is modelled:
 *   - The gas in it (`gas`, m3 of air at the air's pressure). Its pressure is what that gas makes
 *     in the bag's volume now; over `relief` the valve lets the extra out.
 *   - The bag's shape: a tube `diameter` across, squashed to a height `lift` by what is on it. Its
 *     section is then a flat of width w = (pi D - pi y) / 2 between two half-circles of diameter y:
 *     the volume is L (w y + pi y^2 / 4), and the flat, L w, is the area that presses on her.
 *   - Her body over it, as the box round her body's points: the bag rises until it meets that box
 *     (or is full round), and pushes up on her there with pressure x flat area, damped, and holds
 *     her sideways by its rubber's grip. Low and squashed it pushes very hard; nearly round it pushes
 *     little. So whether she comes up, and how high, is her weight against the gas and the bag's shape.
 *   - The exhaust (the hose on a running engine's tailpipe): its cylinders' swept volume, half of it
 *     each turn, falling off as the bag's pressure nears what the engine can push. With the hose
 *     off, the bag lets its gas go and she comes down.
 * Nothing here decides that she rights: the push goes into her model.
 */
const B = CONFIG.kit.bag;
const P0 = 101325;
const QI = new THREE.Quaternion();
const V1 = new THREE.Vector3();
const V2 = new THREE.Vector3();
/** Where along the bag the push is sampled (shares of its length from the middle). */
const ALONG = [-0.4, 0, 0.4];

/** The flat's width and the volume for a bag squashed to height y (per metre of its length). */
export function bagSection(y: number): { flat: number; area: number } {
  const D = B.diameter;
  const h = Math.max(B.flat, Math.min(D, y));
  const flat = Math.max(0, (Math.PI * D - Math.PI * h) / 2);
  return { flat, area: flat * h + (Math.PI * h * h) / 4 };
}

/** Its pressure over the air's (Pa) with `gas` in it, squashed to height y. */
export function bagPressure(gas: number, y: number): number {
  const V = B.length * bagSection(y).area;
  return Math.max(0, (P0 * gas) / V - P0);
}

/** The box round a kind's body points (design frame), for the bag to press on. */
const boxes = new Map<string, { lo: Vec3; hi: Vec3 }>();
function boxOf(spec: string, T: ReturnType<typeof specOf>): { lo: Vec3; hi: Vec3 } {
  let b = boxes.get(spec);
  if (!b) {
    const pts = T.body.points as unknown as Vec3[];
    const lo: Vec3 = [Infinity, Infinity, Infinity];
    const hi: Vec3 = [-Infinity, -Infinity, -Infinity];
    for (const p of pts) for (let i = 0; i < 3; i++) [lo[i], hi[i]] = [Math.min(lo[i], p[i]), Math.max(hi[i], p[i])];
    b = { lo, hi };
    boxes.set(spec, b);
  }
  return b;
}

/**
 * How far up from the ground at (x, z) her body's box is (m; below the ground, negative), or null
 * if the upright through there misses her. (A ray from below the ground, through her box's slabs.)
 */
export function bodyAbove(t: TruckState, x: number, z: number, ground: number): number | null {
  const T = specOf(t);
  const { lo, hi } = boxOf(t.spec, T);
  const COM = kitOf(T).COM;
  // Into her design frame: p_design = q^-1 (p - pos) + COM.
  const qi = QI.set(t.quat[0], t.quat[1], t.quat[2], t.quat[3]).invert();
  const from = ground - 1;
  const ov = V1.set(x - t.pos[0], from - t.pos[1], z - t.pos[2]).applyQuaternion(qi).add(COM);
  const dv = V2.set(0, 1, 0).applyQuaternion(qi);
  const o = [ov.x, ov.y, ov.z];
  const d = [dv.x, dv.y, dv.z];
  let tin = -Infinity;
  let tout = Infinity;
  for (let i = 0; i < 3; i++) {
    if (Math.abs(d[i]) < 1e-9) {
      if (o[i] < lo[i] || o[i] > hi[i]) return null;
      continue;
    }
    const a = (lo[i] - o[i]) / d[i];
    const b = (hi[i] - o[i]) / d[i];
    tin = Math.max(tin, Math.min(a, b));
    tout = Math.min(tout, Math.max(a, b));
  }
  if (tin > tout || tout < 0) return null;
  return tin - 1;
}

/** Let go with the bag in its hand: it is laid flat at (x, z) along `yaw`, and the player keeps its hose's end. */
export function layBag(s: WorldState, id: string, player: EntityId, x: number, z: number, yaw: number): boolean {
  const k = s.kit[id];
  if (!k || k.kind !== 'bag' || k.place !== 'held' || k.holder !== player || k.down || !Number.isFinite(x + z + yaw)) return false;
  Object.assign(k, { down: true, at: [x, z], yaw, gas: 0, lift: B.flat, load: 0 });
  return true;
}

/** Where a truck's tailpipe is (world). */
export function tailpipe(t: TruckState): Vec3 {
  return designToWorld(t, specOf(t).exhaust as unknown as Vec3);
}

/** Where a laid bag's hose leaves it (world): its end nearer the tailpipe side, on the ground. */
export function bagMouth(k: KitPiece): Vec3 {
  const h = B.length / 2 + 0.05;
  const x = k.at[0] + Math.sin(k.yaw) * h;
  const z = k.at[1] + Math.cos(k.yaw) * h;
  return [x, groundHeight(x, z) + 0.05, z];
}

/** The hose's end in the hand goes on a truck's tailpipe, within the hose's length of the bag. */
export function hoseOn(s: WorldState, id: string, player: EntityId, truck: EntityId): boolean {
  const k = s.kit[id];
  const t = s.trucks[truck];
  if (!k || k.kind !== 'bag' || k.place !== 'held' || k.holder !== player || !k.down || !t || t.carried) return false;
  const p = tailpipe(t);
  const m = bagMouth(k);
  if (len3(p[0] - m[0], p[1] - m[1], p[2] - m[2]) > B.hose) return false;
  Object.assign(k, { place: 'rigged', holder: null, ends: [`${truck}/exhaust`, null] });
  return true;
}

/** Each tick, after the hand winches (sim/handWinch.ts clears `haul`): every bag lying on the ground, filled, letting down, and pushing on what is over it. */
export function stepBags(s: WorldState, dt: number): void {
  for (const k of Object.values(s.kit)) {
    if (k.kind !== 'bag') continue;
    const lying = k.place === 'laid' || k.place === 'rigged' || (k.place === 'held' && k.down);
    if (!lying) continue;
    let gas = k.gas ?? 0;
    let p = bagPressure(gas, k.lift ?? B.flat);
    // What goes in: the exhaust of the engine its hose is on, while it runs.
    if (k.place === 'rigged') {
      const t = s.trucks[(k.ends[0] ?? '').split('/')[0]];
      const m = bagMouth(k);
      const pipe = t ? tailpipe(t) : null;
      if (!t || !pipe || len3(pipe[0] - m[0], pipe[1] - m[1], pipe[2] - m[2]) > B.hose + 0.3) {
        // (Pulled off: it lies there with nothing on its hose.)
        Object.assign(k, { place: 'laid', ends: [null, null] });
      } else if (t.engine.running && t.engine.rpm > 0) {
        const swept = specOf(t).engine.cylinders * B.cylinder * (t.engine.rpm / 60) * 0.5;
        gas += swept * Math.max(0, 1 - p / B.engineMost) * dt;
      }
    } else {
      // No hose on: its valve is open, its gas goes, and what it held comes down.
      gas *= Math.max(0, 1 - B.vent * dt);
    }
    gas = Math.max(0, gas);
    // Where her body is over it, the bag rises to meet it; free, it is a round tube.
    const ux = Math.sin(k.yaw);
    const uz = Math.cos(k.yaw);
    let y: number = B.diameter;
    const hits: { t: TruckState; x: number; z: number; g: number; h: number }[] = [];
    for (const t of Object.values(s.trucks)) {
      if (t.carried || Math.abs(t.pos[0] - k.at[0]) > 8 || Math.abs(t.pos[2] - k.at[1]) > 8) continue;
      for (const a of ALONG) {
        const x = k.at[0] + ux * a * B.length;
        const z = k.at[1] + uz * a * B.length;
        const g = groundHeight(x, z);
        const h = bodyAbove(t, x, z, g);
        if (h === null || h > B.diameter) continue;
        hits.push({ t, x, z, g, h });
        y = Math.min(y, h);
      }
    }
    // Slack, the bag only rises as far as its gas fills it (no pressure); with more, round and pressed.
    const full = B.length * bagSection(B.diameter).area;
    let free: number = B.diameter;
    if (gas < full) {
      let lo: number = B.flat;
      let hi: number = B.diameter;
      for (let i = 0; i < 20; i++) {
        const mid = (lo + hi) / 2;
        if (B.length * bagSection(mid).area < gas) lo = mid;
        else hi = mid;
      }
      free = lo;
    }
    y = Math.max(B.flat, Math.min(y, free));
    // The relief valve: no more than `relief` over the air in what it holds now.
    const V = B.length * bagSection(y).area;
    gas = Math.min(gas, (V * (P0 + B.relief)) / P0);
    k.gas = gas;
    k.lift = y;
    p = bagPressure(gas, y);
    // The push: pressure on the flat, shared among the places her body is down on it.
    const area = B.length * bagSection(y).flat;
    const on = hits.filter((o) => o.h <= y + 0.03);
    const force = p * area;
    k.load = on.length ? force : 0;
    if (!on.length || force <= 0) continue;
    for (const o of on) {
      const at: Vec3 = [o.x, o.g + Math.max(B.flat, o.h), o.z];
      const v = velocityAt(o.t, at);
      const share = force / on.length;
      const up = Math.max(0, share - B.damping * v[1]);
      // (Its rubber holds her against sliding off it.)
      const most = B.grip * up;
      const fx = Math.max(-most, Math.min(most, -4000 * v[0]));
      const fz = Math.max(-most, Math.min(most, -4000 * v[2]));
      (o.t.haul ??= []).push({ at, f: [fx, up, fz] });
    }
  }
}
