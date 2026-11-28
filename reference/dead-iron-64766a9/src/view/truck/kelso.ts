import * as THREE from 'three';
import { CONFIG } from '../../config';
import { PAINT as P } from './layout';
import { drum, rod, span, type G, type V3 } from './shapes';

/**
 * THE KELSO ENGINE CRANE (CONFIG.vehicles.kelso; change set 222): the workshop's rolling engine
 * crane, drawn for her. An original design of the common kind: a low base on two swivelling
 * castors with a counterweight of iron plates and a push handle behind; two long LEGS forward on
 * small wheels, which run in under a truck's front; an upright MAST braced to the legs; on its
 * head the BOOM on a pin, raised by a hydraulic RAM from a lug low on the mast, worked by a hand
 * pump; a chain block hung under the boom's head. The pump's four buttons are on a box on the
 * mast, facing whoever stands at her handle.
 *
 * Design frame: x right, y up from the ground, +z along her legs (where her boom reaches; slew 0),
 * her handle at -z. Painted workshop red (her `base` colour, CONFIG.shop.base) with bare steel.
 */
const K = CONFIG.vehicles.kelso;
const C = K.crane;
const R = K.wheel.radius;
/** Her legs: their middles across her, top and bottom, from the base forward to their ends. */
const LEG = { x: 0.38, y0: 2 * R + 0.05, y1: 2 * R + 0.13, z0: -0.2, z1: K.axles.rear.z + 0.12 } as const;
/** Her base's frame: across her at the castors and at the mast. */
const BASE = { y0: 2 * R + 0.05, y1: 2 * R + 0.15, back: K.axles.front.z - 0.08, front: 0.12 } as const;
/** The mast, from the base to the boom's pin (`crane.pivot`). */
const MAST = { half: 0.06, deep: 0.07 } as const;
/** The boom's ram: its foot on the mast (from the pin, in the boom's slewing frame), and where its rod end is on the boom (along it, below it). */
export const KELSO_RAM = { foot: [0, -0.88, 0.12], along: 0.78, drop: 0.09 } as const;
/** The pump's box on the mast, facing aft (to her handle): the middle of its face (design frame). */
export const KELSO_BOX = { x: 0, y: 1.08, z: -MAST.deep - 0.02 } as const;
/** The pump's four buttons on its face (x across as you face it, y up, from its middle). */
export const KELSO_BUTTONS = [
  { channel: 'jibUp', label: 'Crane: pump the boom up (hold)', x: -0.06, y: 0.045, color: 0x2f5f9a },
  { channel: 'jibDown', label: 'Crane: let the boom down (hold)', x: -0.06, y: -0.045, color: 0x2f5f9a },
  { channel: 'hoistIn', label: 'Crane: chain up (hold)', x: 0.06, y: 0.045, color: 0x2f6b34 },
  { channel: 'hoistOut', label: 'Crane: chain down (hold)', x: 0.06, y: -0.045, color: 0x8e2b22 },
] as const;
export const KELSO_WORDS: [string, number][] = [
  ['BOOM', -0.06],
  ['CHAIN', 0.06],
];
/** Her push handle's bar (design frame): its middle, and half its width. */
export const KELSO_HANDLE = { at: CONFIG.workCrane.handle as unknown as V3, half: 0.24 } as const;

/** Everything of her that does not move: base, castors' forks, legs, mast, braces, counterweight, handle, the pump's box. */
export function kelsoParts(): { body: G[]; glass: G[]; door: G[]; doorGlass: { left: G; right: G }; doorHinge: V3; doorHandles: V3[]; lid: { parts: G[]; hinge: V3; handles: V3[] } } {
  const g: G[] = [];
  const red = P.lampRed;
  // ---- the base: two side members and two cross members, the castors' forks under it ----
  for (const s of [-1, 1]) g.push(span(s * LEG.x - 0.04, s * LEG.x + 0.04, BASE.y0, BASE.y1, BASE.back, BASE.front, red, 'army'));
  for (const z of [K.axles.front.z, 0]) g.push(span(-K.axles.front.halfTrack - 0.05, K.axles.front.halfTrack + 0.05, BASE.y0, BASE.y1, z - 0.05, z + 0.05, red, 'army'));
  for (const s of [-1, 1]) {
    const x = s * K.axles.front.halfTrack;
    // (A castor's swivel plate under the base; the wheel's own fork is too small to draw.)
    g.push(drum('y', 0.045, 0.02, [x, BASE.y0 - 0.012, K.axles.front.z], P.steel, 8, 'bare'));
  }
  // ---- the legs: box steel forward from the base, their wheels in forks at the ends ----
  for (const s of [-1, 1]) {
    const x = s * LEG.x;
    g.push(span(x - 0.04, x + 0.04, LEG.y0, LEG.y1, LEG.z0, LEG.z1, red, 'army'));
    // (Each leg's wheel turns on a pin through a block under the leg's end.)
    g.push(span(x - 0.03, x + 0.03, LEG.y0 - 0.008, LEG.y0, K.axles.rear.z - 0.03, K.axles.rear.z + 0.03, P.steel, 'bare'));
  }
  // ---- the mast, braced back to the base and forward to the legs ----
  const top = C.pivot[1];
  g.push(span(-MAST.half, MAST.half, BASE.y1, top - 0.04, -MAST.deep, MAST.deep, red, 'army'));
  for (const s of [-1, 1]) {
    g.push(rod([s * LEG.x, LEG.y1, 0.75], [s * MAST.half, 0.75, MAST.deep], 0.022, red, 6, 'army'));
    g.push(rod([s * LEG.x, BASE.y1, BASE.back + 0.1], [s * MAST.half, 0.7, -MAST.deep], 0.02, red, 6, 'army'));
  }
  // The pin's cheeks at the mast's head, and the ram's lug low on its front.
  for (const s of [-1, 1]) g.push(span(s * 0.06 - 0.012, s * 0.06 + 0.012, top - 0.12, top + 0.06, -0.06, 0.08, red, 'army'));
  g.push(drum('x', 0.025, 0.16, [0, top, C.pivot[2]], P.steel, 8, 'bare'));
  const foot: V3 = [0, top + KELSO_RAM.foot[1], C.pivot[2] + KELSO_RAM.foot[2]];
  g.push(span(-0.03, 0.03, foot[1] - 0.05, foot[1] + 0.03, MAST.deep, foot[2] + 0.03, P.chassis, 'chassis'));
  // ---- the counterweight: iron plates on the base behind the mast ----
  for (let k = 0; k < 4; k++) g.push(span(-0.3, 0.3, BASE.y1 + k * 0.075, BASE.y1 + k * 0.075 + 0.07, BASE.back + 0.06, -0.12, P.iron, 'machinery'));
  // ---- the handle: two tubes back from the mast to a bar with grips ----
  const H = KELSO_HANDLE;
  for (const s of [-1, 1]) g.push(rod([s * MAST.half, H.at[1] - 0.12, -MAST.deep], [s * H.half, H.at[1], H.at[2]], 0.016, P.steel, 6, 'bare'));
  g.push(drum('x', 0.018, 2 * H.half + 0.04, H.at, P.steel, 8, 'bare'));
  for (const s of [-1, 1]) g.push(drum('x', 0.024, 0.11, [s * (H.half - 0.06), H.at[1], H.at[2]], P.rubber, 8, 'rubber'));
  // ---- the pump's box on the mast, facing aft: its face is where the buttons are (truckView.ts puts them on it) ----
  const B = KELSO_BOX;
  g.push(span(B.x - 0.12, B.x + 0.12, B.y - 0.08, B.y + 0.09, B.z + 0.005, -MAST.deep, P.chassis, 'chassis'));
  // (The pump's own lever beside it, worked by the buttons: drawn, not taken.)
  g.push(rod([0.08, 0.62, MAST.deep + 0.03], [0.2, 0.95, MAST.deep + 0.2], 0.012, P.steel, 5, 'bare'));
  const none = new THREE.BufferGeometry();
  return { body: g, glass: [], door: [], doorGlass: { left: none, right: none }, doorHinge: [0, 0, 0], doorHandles: [], lid: { parts: [], hinge: [0, 0, 0], handles: [] } };
}

/** The boom's pin cheeks, in the frame that would slew (hers does not): nothing more than the mast already has. */
export function kelsoHead(): G[] {
  return [span(-0.02, 0.02, -0.02, 0.02, -0.02, 0.02, P.steel, 'bare')];
}

/**
 * Her boom, in its own frame: the pin at the origin, the boom along +z, `crane.length` m to the
 * chain block's eye at its head. A box-section boom, the ram's lug under it, the chain block
 * hung at the head (the chain and hook below are the game's own, drawn from her winch).
 */
export function kelsoBoom(): G[] {
  const g: G[] = [];
  const L = C.length;
  const red = P.lampRed;
  g.push(span(-0.045, 0.045, -0.055, 0.055, -0.12, L - 0.04, red, 'army'));
  g.push(span(-0.02, 0.02, -KELSO_RAM.drop - 0.03, -0.055, KELSO_RAM.along - 0.05, KELSO_RAM.along + 0.05, P.chassis, 'chassis'));
  // The chain block's eye and its body at the head.
  for (const s of [-1, 1]) g.push(span(s * 0.03 - 0.006, s * 0.03 + 0.006, -0.1, 0.03, L - 0.08, L + 0.03, P.steel, 'bare'));
  g.push(drum('x', 0.018, 0.08, [0, -0.06, L], P.steel, 8, 'bare'));
  g.push(span(-0.05, 0.05, -0.24, -0.09, L - 0.06, L + 0.06, P.iron, 'machinery'));
  return g;
}

/** One of her small wheels (its axle along x, at the origin), solid rubber on a steel hub. */
export function kelsoWheel(): G[] {
  return [drum('x', R, K.wheel.width, [0, 0, 0], P.rubber, 12, 'rubber'), drum('x', R * 0.45, K.wheel.width + 0.01, [0, 0, 0], P.steel, 8, 'bare')];
}
