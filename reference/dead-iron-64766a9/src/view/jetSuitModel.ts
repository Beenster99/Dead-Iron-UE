import * as THREE from 'three';
import { part } from './geometry';

/**
 * THE ARDVRECK JET SUIT'S SHAPES (docs/JET_SUIT_PLAN.md; our own design, no maker's marks): a
 * back unit (harness plate, a safety-orange diesel tank, two small turbines standing either side
 * of it, exhausts down) and two forearm pods (two turbines side by side under a grip bar, their
 * exhausts past the fist). Pieces with their colours in the vertices, merged by the caller.
 *
 * Frames:
 *   - the back unit's: the wearer's back between the shoulder blades at the origin, +y up, the
 *     wearer facing -z (the unit stands out behind, +z);
 *   - a pod's: the hand's grip at the origin, the exhaust toward -z (where the hand points), +y
 *     the back of the hand.
 */
const DARK = 0x2b2e31;
const STEEL = 0x9ea3a6;
const ORANGE = 0xd8661c;
const BLACK = 0x161718;

const box = (w: number, h: number, d: number, x: number, y: number, z: number, c: number) => part(new THREE.BoxGeometry(w, h, d).translate(x, y, z), c);
/** A round piece along y, from `r0` at its bottom to `r1` at its top. */
const tube = (r0: number, r1: number, h: number, x: number, y: number, z: number, c: number, sides = 10) => part(new THREE.CylinderGeometry(r1, r0, h, sides).translate(x, y, z), c);

/** Where the back unit's two exhausts are, in its frame (their flames go down from there). */
export const BACK_NOZZLES: readonly [number, number, number][] = [
  [-0.2, -0.24, 0.13],
  [0.2, -0.24, 0.13],
];
/** Where a pod's exhausts are (between its two turbines), in its frame: its flame goes along -z. */
export const POD_NOZZLE: [number, number, number] = [0, -0.05, -0.13];
/** The start switch on top of the left pod, in its frame. */
export const POD_SWITCH: [number, number, number] = [0, 0.035, 0.1];
/** The tank's filler cap, in the back unit's frame. */
export const FILLER: [number, number, number] = [0.07, 0.2, 0.12];

/** One small turbine along y: intake ring at the top, the case, the exhaust cone at the bottom. */
function turbine(x: number, y: number, z: number, len: number, r: number): THREE.BufferGeometry[] {
  return [
    tube(r * 1.05, r * 1.05, 0.02, x, y + len / 2, z, STEEL),
    tube(r, r, len - 0.06, x, y + 0.01, z, DARK),
    tube(r * 0.62, r * 0.9, 0.05, x, y - len / 2 + 0.01, z, STEEL),
  ];
}

export function backUnitParts(): THREE.BufferGeometry[] {
  const p: THREE.BufferGeometry[] = [];
  // Harness plate on the back, and its straps over the shoulders and round the waist.
  p.push(box(0.34, 0.5, 0.03, 0, 0, 0.03, BLACK));
  for (const s of [-1, 1]) p.push(box(0.05, 0.02, 0.26, s * 0.11, 0.26, -0.09, BLACK), box(0.05, 0.36, 0.02, s * 0.11, 0.08, -0.22, BLACK));
  p.push(box(0.4, 0.05, 0.02, 0, -0.2, -0.22, BLACK), box(0.02, 0.05, 0.25, -0.2, -0.2, -0.1, BLACK), box(0.02, 0.05, 0.25, 0.2, -0.2, -0.1, BLACK));
  // The tank: a rounded box of orange, its filler cap on top.
  p.push(box(0.26, 0.34, 0.13, 0, 0.0, 0.12, ORANGE), tube(0.06, 0.06, 0.13, 0, 0.17, 0.12, ORANGE, 12));
  p.push(tube(0.022, 0.022, 0.03, FILLER[0], FILLER[1] - 0.01, FILLER[2], BLACK, 8));
  // Two turbines either side of it, on arms off the plate.
  for (const [x, , z] of BACK_NOZZLES) {
    p.push(...turbine(x, -0.02, z, 0.4, 0.055));
    p.push(box(0.08, 0.03, 0.08, x * 0.75, 0.1, (z + 0.04) / 2 + 0.02, STEEL), box(0.08, 0.03, 0.08, x * 0.75, -0.12, (z + 0.04) / 2 + 0.02, STEEL));
  }
  return p;
}

export function armPodParts(left: boolean): THREE.BufferGeometry[] {
  const p: THREE.BufferGeometry[] = [];
  // Two turbines side by side along the forearm, under the hand, their exhausts past the fist.
  for (const x of [-0.042, 0.042]) for (const g of turbine(0, 0, 0, 0.3, 0.036)) p.push(g.rotateX(-Math.PI / 2).translate(x, -0.05, 0.03));
  // The cradle along the forearm, the grip bar across the fist, and a strap round the forearm.
  p.push(box(0.15, 0.015, 0.3, 0, -0.008, 0.06, BLACK), box(0.03, 0.03, 0.04, 0, 0.0, 0, DARK));
  p.push(box(0.13, 0.05, 0.03, 0, 0.03, 0.2, BLACK));
  // The start switch, on the left one: a red button on a guard.
  if (left) p.push(box(0.04, 0.012, 0.04, POD_SWITCH[0], POD_SWITCH[1] - 0.012, POD_SWITCH[2], DARK), tube(0.011, 0.011, 0.012, POD_SWITCH[0], POD_SWITCH[1], POD_SWITCH[2], 0xc8241c, 8));
  return p;
}

/** The suit lying or carried: the back unit standing on its turbines, the pods in front of it; its carry handle (the top of the tank) at the origin. */
export function suitPackParts(): THREE.BufferGeometry[] {
  const p = backUnitParts().map((g) => g.translate(0, -0.27, -0.12));
  for (const [x, left] of [[-0.1, true], [0.1, false]] as const) for (const g of armPodParts(left)) p.push(g.rotateX(Math.PI / 2).translate(x, -0.33, -0.3));
  return p;
}
/** The filler in the carried suit's frame (`suitPackParts`). */
export const PACK_FILLER: [number, number, number] = [FILLER[0], FILLER[1] - 0.27, FILLER[2] - 0.12];
