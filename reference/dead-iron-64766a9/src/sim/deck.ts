import * as THREE from 'three';
import { CONFIG } from '../config';
import { specOf, type VehicleSpec } from './specs';
import { designToWorld, G, kitOf } from './vehicle';
import { winchSpeed } from './winch';
import { isLashed, tidyLashes } from './lash';
import type { TruckState, WorldState } from './world';
import { len2, len3 } from '../core/math';

/**
 * A LORRY THAT CARRIES A CASUALTY (docs/WRECKS_AND_VEHICLES_PLAN.md, step T1).
 *
 * What is modelled (change set 154: "physics all the way up the ramps"). With her ramps let
 * down, a lorry's ramps, sloping tail and deck are a SURFACE (`deck.rail`, in the lorry's own
 * frame: a line of heights from the ramps' foot along her, as wide as her body) that the
 * wheels of any truck read as they read the ground (`deckSurface`, called from `underWheel`
 * in sim/vehicle.ts), firm steel with its own grip (`CONFIG.truck.deckGrip`). So a casualty
 * going up is a truck on her own wheels the whole way: the winch's cable (or her own engine)
 * hauls her, her weight pulls her back down the slope, her tyres grip or slip, her belly
 * can ground on the ramps' break, and let go on the slope she rolls back. A truck whose
 * wheels are on a deck tells the lorry (`deckBearing`: what share of her weight is on it,
 * and where): the lorry feels that much weight and mass (`stepTruck`), so her tail sinks as
 * the casualty comes aboard. The lorry and the casualty are not solid to each other's
 * footprint while she is docked (`docked`).
 *
 * At the top (her leading axle at the headboard) the lorry's STRAPS take her: she is
 * `carried`, placed on the rails each tick and not stepped, so she goes where the lorry goes
 * and cannot be thrown off on the road (she is held as if chocked and strapped: the lorry
 * is not a ramp-and-deck simulation at speed). Paying the winch out from there lets her go:
 * she is a truck again, on the deck, and rolls down the ramps held back by the cable.
 *
 * Not modelled: the ramps' own deflection, and the lorry bearing the casualty's tyre
 * forces (only her weight and mass).
 */

type Deck = NonNullable<VehicleSpec['deck']>;

/** The rails' height above the lorry's ground line at `z` along her (design frame). */
export function railHeight(D: Deck, z: number): number {
  const r = D.rail;
  if (z >= r[0][0]) return r[0][1];
  for (let i = 1; i < r.length; i++) {
    if (z >= r[i][0]) {
      const k = (r[i - 1][0] - z) / (r[i - 1][0] - r[i][0]);
      return r[i - 1][1] + (r[i][1] - r[i - 1][1]) * k;
    }
  }
  return r[r.length - 1][1];
}

/** How far up the rails a leading axle goes: from the ramps' foot to the headboard. */
export const railEnd = (D: Deck): number => D.rail[0][0] - D.stop;

/** Is she right home on the deck (her leading axle at the headboard)? */
export const homeOnDeck = (lorry: TruckState, c: TruckState): boolean => {
  const D = specOf(lorry).deck;
  return !!D && !!c.carried && c.carried.s >= railEnd(D) - 0.05;
};

/**
 * Is her driver driving her OFF the deck (change set 252: the owner drove a tank up a trailer's
 * ramps, and could not take her off again)? Strapped down she stays; with her handbrake off and
 * no straps on her wheels, her driver in the gear that takes her away from the headboard (reverse
 * for a truck that went up nose first, a forward gear for one that went up tail first) and the
 * throttle open, she is let go, a truck on her own tracks or wheels on the deck again.
 */
export const drivesOff = (c: TruckState, end: 'front' | 'rear'): boolean => !!c.driver && !c.handbrake && c.throttle > 0.05 && (end === 'front' ? c.gear < 0 : c.gear > 0);

/** The lorries whose ramps are down this tick (set from the world by `useDecks`, as the bridges are). */
const LORRIES: TruckState[] = [];
export function useDecks(trucks: Record<string, TruckState>): void {
  LORRIES.length = 0;
  for (const t of Object.values(trucks)) if (t.ramps && specOf(t).deck && !t.carried) LORRIES.push(t);
}

/** What `deckSurface` found: the lorry whose deck it is and the surface's normal in the world. */
export const deckHit: { lorry: TruckState | null; n: [number, number, number]; x: number; span: number } = { lorry: null, n: [0, 1, 0], x: 0, span: 0 };

/** How far in front of the headboard and either side of her body the surface is read (m). */
const dn = new THREE.Vector3();

/** How far either side of her centre line her ramps and deck reach at design z: her body's half width and `deckEdge`, flaring by `deckFlare` more toward the ramps' foot. */
function deckWidth(L: TruckState, D: Deck, z: number): number {
  const crest = D.rail[D.rail.length - 1][0];
  const foot = D.rail[0][0];
  return specOf(L).body.rub.half + CONFIG.truck.deckEdge + CONFIG.truck.deckFlare * Math.min(1, Math.max(0, (z - crest) / (foot - crest)));
}

/**
 * The height of a lorry's deck, ramps and tail at the world point (x, z), or -Infinity where
 * there is none: the point must be inside the lorry's body width and between the headboard and
 * the ramps' foot, and the surface must not be above `hint` (a wheel's mounting point: under
 * the deck it is no surface). `self`: the lorry's own wheels never read her own deck.
 */
export function deckSurface(x: number, z: number, hint: number, self: string): number {
  deckHit.lorry = null;
  for (const L of LORRIES) {
    if (L.id === self) continue;
    const D = specOf(L).deck!;
    // Where the point is along her and across her, with the surface's height found by a few rounds
    // (she may stand a little off level).
    let y = hint - 0.9;
    let h = 0;
    let ok = true;
    let span = 0;
    for (let k = 0; k < 3; k++) {
      worldToDesign(L, [x, y, z], a);
      // (As wide as her platform and a little more, and flared at the foot so a truck that arrives a little
      // off her line is funnelled on to the ramps: change set 154.)
      span = deckWidth(L, D, a.z);
      if (Math.abs(a.x) > span || a.z > D.rail[0][0] || a.z < D.stop) {
        ok = false;
        break;
      }
      h = railHeight(D, a.z);
      y = designToWorld(L, [a.x, h, a.z])[1];
    }
    if (!ok || y > hint + 0.05) continue;
    // The slope along her gives the surface's tilt: the normal leans toward the tail on a ramp.
    const dz = 0.05;
    const slope = (railHeight(D, a.z + dz) - railHeight(D, a.z - dz)) / (2 * dz);
    dn.set(0, 1, -slope).normalize();
    qi.set(L.quat[0], L.quat[1], L.quat[2], L.quat[3]);
    dn.applyQuaternion(qi);
    deckHit.lorry = L;
    deckHit.n = [dn.x, dn.y, dn.z];
    deckHit.x = a.x;
    deckHit.span = span;
    return y;
  }
  return -Infinity;
}

/**
 * What a truck standing (in part) on a lorry's deck tells her (set by the truck's own step, read
 * by the lorry's): `share` of her weight is on it (0 to 1, smoothed), pressing about `at` (world).
 */
export const deckBearing = new Map<string, { lorry: string; share: number; at: [number, number, number] }>();

/** Is this truck close to the lorry's ramps' foot or on her deck, the ramps down: close enough that the two are not solid to each other? */
export function docked(L: TruckState, c: TruckState): boolean {
  const D = specOf(L).deck;
  if (!D || !L.ramps || L === c) return false;
  worldToDesign(L, c.pos, b);
  return Math.abs(b.x) < specOf(L).body.rub.half + 1.2 && b.z > D.stop - 1 && b.z < D.rail[0][0] + 3.5;
}

/**
 * The casualty's leading and trailing axles, along her own length (design z). A six-wheeler's
 * rear bogie bears on the rails at its middle, between its two axles, which share her load
 * there (owner, 21 Nov 2026: a Surveyor would not go up the trailer's ramps: "the winch
 * stopped"; until then six-wheelers were refused, "a bogie would need a third point").
 */
function axlesOf(c: TruckState, end: 'front' | 'rear'): { lead: number; trail: number } {
  const A = specOf(c).axles;
  const rear = A.rear2 ? (A.rear.z + A.rear2.z) / 2 : A.rear.z;
  return end === 'front' ? { lead: A.front.z, trail: rear } : { lead: rear, trail: A.front.z };
}

const q = new THREE.Quaternion();
const qi = new THREE.Quaternion();
const rel = new THREE.Quaternion();
const qc = new THREE.Quaternion();
const qf = new THREE.Quaternion();
const m4 = new THREE.Matrix4();
const xc = new THREE.Vector3();
const yc = new THREE.Vector3();
const zc = new THREE.Vector3();
const a = new THREE.Vector3();
const b = new THREE.Vector3();

/** A point in the world, in a truck's design frame. */
function worldToDesign(t: TruckState, p: readonly number[], out: THREE.Vector3): THREE.Vector3 {
  qi.set(t.quat[0], t.quat[1], t.quat[2], t.quat[3]).invert();
  return out.set(p[0] - t.pos[0], p[1] - t.pos[1], p[2] - t.pos[2]).applyQuaternion(qi).add(kitOf(specOf(t)).COM);
}

/** Put a carried truck where the rails have her: her place, how she lies, and the lorry's motion there. */
export function placeOnRails(lorry: TruckState, c: TruckState): void {
  const D = specOf(lorry).deck;
  const k = c.carried;
  if (!D || !k) return;
  const { lead, trail } = axlesOf(c, k.end);
  const wb = Math.abs(trail - lead);
  const z1 = D.rail[0][0] - k.s;
  const z2 = z1 + wb;
  const h1 = railHeight(D, z1);
  const h2 = railHeight(D, z2);
  // Her own axes in the lorry's frame: z from her front axle to her rear, x to her right.
  const front = k.end === 'front';
  zc.set(0, h2 - h1, z2 - z1).normalize();
  if (!front) zc.negate();
  xc.set(front ? 1 : -1, 0, 0);
  yc.crossVectors(zc, xc);
  rel.setFromRotationMatrix(m4.makeBasis(xc, yc, zc));
  // Her centre of mass: from her leading axle's place on the rails.
  a.set(0, 0, -lead).add(kitOf(specOf(c)).COM).applyQuaternion(rel).add(b.set(0, h1, z1));
  const at = designToWorld(lorry, [a.x, a.y, a.z]);
  q.set(lorry.quat[0], lorry.quat[1], lorry.quat[2], lorry.quat[3]);
  qc.copy(q).multiply(rel);
  if (k.from) {
    // Just taken: brought square from where she stood, over the first of the rails.
    const u = Math.min(1, Math.max(0, k.settle ?? 1));
    const w = u * u * (3 - 2 * u);
    qf.set(k.from.quat[0], k.from.quat[1], k.from.quat[2], k.from.quat[3]);
    qc.copy(qf.slerp(qc, w));
    for (let i = 0; i < 3; i++) at[i] = k.from.pos[i] + (at[i] - k.from.pos[i]) * w;
  }
  c.pos = at;
  c.quat = [qc.x, qc.y, qc.z, qc.w];
  // She moves as that point of the lorry does.
  const r = [at[0] - lorry.pos[0], at[1] - lorry.pos[1], at[2] - lorry.pos[2]];
  const w = lorry.angVel;
  c.vel = [lorry.vel[0] + w[1] * r[2] - w[2] * r[1], lorry.vel[1] + w[2] * r[0] - w[0] * r[2], lorry.vel[2] + w[0] * r[1] - w[1] * r[0]];
  c.angVel = [w[0], w[1], w[2]];
  c.speed = 0;
  for (const wheel of c.wheels) wheel.omega = 0;
}

/** Which truck (and which end of her) a lorry's hook is on, if it is on a truck's front or rear tow hook. */
function onHook(lorry: TruckState, trucks: Record<string, TruckState>): { c: TruckState; end: 'front' | 'rear'; name: string } | null {
  const w = lorry.winch;
  if (w.hook !== 'anchored' || !w.anchor) return null;
  const [id, name] = w.anchor.split('/');
  const c = trucks[id];
  // (Either of her front towing eyes is her front: `front`, `frontLeft`.)
  const end = name === 'rear' ? 'rear' : name === 'front' || name === 'frontLeft' ? 'front' : null;
  return c && c !== lorry && end ? { c, end, name } : null;
}

/**
 * One tick of every transporter's deck: the straps take a truck that has come right home on
 * the deck, a carried one is let go when the winch is paid out, and each carried truck is
 * placed on the rails. Run after the trucks' own steps. Returns the trucks let go this tick
 * (they must be woken).
 */
export function stepDecks(s: WorldState, dt: number): TruckState[] {
  const trucks = s.trucks;
  const freed: TruckState[] = [];
  for (const c of Object.values(trucks)) {
    const k = c.carried;
    if (!k) continue;
    const lorry = trucks[k.by];
    const D = lorry ? specOf(lorry).deck : null;
    if (!lorry || !D) {
      c.carried = null;
      freed.push(c);
      continue;
    }
    const hook = onHook(lorry, trucks);
    const hooked = hook?.c === c;
    const w = lorry.winch;
    if (hooked) w.tension = 0;
    // Strapped down (a strap on every wheel) or her HANDBRAKE on (owner, 23 Nov 2026: "if the handbrake's
    // on for the truck ... on the back, you should just lock it in position"), or not. Not, she is carried
    // only while the lorry is slow: driven off with her loose, she is let go and slides on the deck.
    // (Her handbrake stands for the chocks and straps a crew would put on her: the same hold, one lever.)
    k.lashed = isLashed(s, c) || c.handbrake;
    if (!k.lashed && !k.from && len2(lorry.vel[0], lorry.vel[2]) > CONFIG.lash.slide) {
      placeOnRails(lorry, c);
      c.carried = null;
      deckBearing.delete(c.id);
      freed.push(c);
      continue;
    }
    // DRIVEN OFF (change set 252): her driver has her handbrake off, no straps on her, the ramps down, the
    // lorry stopped, and drives her away from the headboard: she is a truck again, and goes down the ramps on her own power
    // (the cable, if the lorry's hook is on her, holds her back as it does any truck: pay it out).
    if (!k.from && !k.lashed && lorry.ramps && drivesOff(c, k.end) && len2(lorry.vel[0], lorry.vel[2]) <= CONFIG.lash.slide) {
      placeOnRails(lorry, c);
      c.carried = null;
      deckBearing.delete(c.id);
      freed.push(c);
      continue;
    }
    // The winch worked with the straps off her (change set 154): paid out, she is let down the deck on the
    // winch's brake at the drum's speed until her weight is on the slope (`letGo` m of her trailing
    // axle past the crest of the ramps), and then she is a truck on the ramps again, held by the
    // cable alone; wound in, she is drawn back to the headboard.
    // (Not with the straps on her wheels or her handbrake on: they have to come off first.)
    if (hooked && lorry.ramps && lorry.winchLever !== 0 && !k.from && !k.lashed) {
      k.s = Math.min(railEnd(D), k.s + lorry.winchLever * winchSpeed(lorry) * dt);
      // (Once her trailing axle is `letGo` m down the slope, past the crest, her weight takes her down and the cable holds her.)
      const { lead, trail } = axlesOf(c, k.end);
      const tailZ = D.rail[0][0] - k.s + Math.abs(trail - lead);
      if (lorry.winchLever < 0 && tailZ >= D.rail[D.rail.length - 1][0] + D.letGo) {
        placeOnRails(lorry, c);
        c.carried = null;
        deckBearing.delete(c.id);
        freed.push(c);
        // (The cable is taut as she is let go, stretched as it will be holding her on the slope: the drum's
        // brake takes her weight at once, and she goes down at the speed it pays out, not with a jerk.)
        const W = specOf(lorry).winch;
        const p = designToWorld(c, (specOf(c).towPoints as unknown as Record<string, number[]>)[hook!.name]);
        const f = designToWorld(lorry, W.fairlead);
        w.cable = Math.max(W.minCable, len3(p[0] - f[0], p[1] - f[1], p[2] - f[2]) - (specOf(c).mass * G * 0.5) / W.stiffness);
        continue;
      }
    }
    // (Just taken: brought square from where she stood over the first part of a second.)
    if (k.settle !== undefined) {
      k.settle += dt / D.settle;
      if (k.settle >= 1) {
        k.from = null;
        delete k.settle;
      }
    }
    placeOnRails(lorry, c);
    if (hooked) {
      // The hook rides with her; the cable is as long as it is to her.
      const p = designToWorld(c, (specOf(c).towPoints as unknown as Record<string, number[]>)[hook!.name]);
      const f = designToWorld(lorry, specOf(lorry).winch.fairlead);
      w.hookPos = p;
      w.cable = Math.max(specOf(lorry).winch.minCable, len3(p[0] - f[0], p[1] - f[1], p[2] - f[2]));
      w.slipping = false;
    }
  }
  tidyLashes(s);
  // Taking a truck that has come home: her leading axle at the headboard, on her wheels, the
  // winch not being paid out (that is what lets her go).
  for (const lorry of LORRIES) {
    const D = specOf(lorry).deck!;
    if (lorry.winchLever < 0 || Object.values(trucks).some((o) => o.carried?.by === lorry.id)) continue;
    for (const c of Object.values(trucks)) {
      // (Nothing over what the deck is rated for is strapped down: she stands loose on it, as heavy as she is.)
      if (c === lorry || c.carried || deckBearing.get(c.id)?.lorry !== lorry.id || specOf(c).mass > D.capacity) continue;
      // Which end of her leads (the way she faces along the lorry), and where that axle is.
      q.set(lorry.quat[0], lorry.quat[1], lorry.quat[2], lorry.quat[3]);
      qc.set(c.quat[0], c.quat[1], c.quat[2], c.quat[3]);
      const along = zc.set(0, 0, 1).applyQuaternion(qc).dot(xc.set(0, 0, 1).applyQuaternion(q));
      const end: 'front' | 'rear' = along > 0 ? 'front' : 'rear';
      // (Not while her driver is driving her off: she would be strapped again the moment she was let go. Change set 252.)
      if (drivesOff(c, end)) continue;
      const { lead } = axlesOf(c, end);
      const p = worldToDesign(lorry, designToWorld(c, [0, 0, lead]), a);
      const s = D.rail[0][0] - p.z;
      if (s < railEnd(D) - D.home || Math.abs(p.x) > D.side || Math.abs(along) < Math.cos((D.alignDeg * Math.PI) / 180)) continue;
      if (yc.set(0, 1, 0).applyQuaternion(qc).y < 0.8) continue;
      c.carried = { by: lorry.id, s: railEnd(D), end, s0: railEnd(D), settle: 0, from: { pos: [c.pos[0], c.pos[1], c.pos[2]], quat: [c.quat[0], c.quat[1], c.quat[2], c.quat[3]] } };
      c.pulled = null;
      deckBearing.delete(c.id);
      break;
    }
  }
  return freed;
}
