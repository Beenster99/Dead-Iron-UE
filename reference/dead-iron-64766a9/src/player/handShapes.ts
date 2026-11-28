/**
 * The hands (Workboat World's, of 4 Nov 2026, where the owner had them made in place of the
 * mitts: chunky, faceted, low-poly hands with real fingers). Drawn for your own hands in VR
 * (player/ownHands.ts) and players' figures (view/avatarView.ts), through
 * view/avatarOutfits.ts handGeometry, in the outfit's glove colour with a darker cuff.
 *
 * Made in a frame with -z forward (where the index finger points), +y up, the controller's
 * handle running up and down through the fist at the origin, the back of the hand out to the
 * side (+x for the right hand, `side` +1; -x for the left, -1), the wrist back (+z). They are
 * turned onto the controller by CONFIG.avatar.handTurn.
 *
 * Built from a few shapes, one merged geometry per pose:
 *   - the back of the hand: a bevelled block beside the handle, its knuckles at the front;
 *   - four fingers, each three short faceted segments from its knuckle, bent at each joint
 *     round the handle (about the up axis, toward the palm side);
 *   - the thumb, two segments from the top of the hand, laid along each pose's own way;
 *   - the cuff: a short band at the wrist, angled back and down toward the forearm.
 * Each pose is a set of joint angles (CURLS) and thumb directions (THUMBS): no animation, the
 * gesture swaps the whole shape. Original design: a generic low-poly hand.
 */
import * as THREE from 'three';
import { RoundedBoxGeometry } from 'three/addons/geometries/RoundedBoxGeometry.js';
import { mergeParts, part } from '../view/geometry';
import type { HandPose } from './handGesture';

const D = Math.PI / 180;

/** The fingers, index to little: knuckle height (m), segment lengths (m: base, middle, tip), thickness (radius, m). */
const FINGERS: { y: number; len: [number, number, number]; r: number }[] = [
  { y: 0.0305, len: [0.036, 0.022, 0.019], r: 0.0118 },
  { y: 0.0095, len: [0.039, 0.025, 0.02], r: 0.0122 },
  { y: -0.0115, len: [0.036, 0.023, 0.019], r: 0.0116 },
  { y: -0.0315, len: [0.029, 0.018, 0.016], r: 0.0104 },
];
/** Where the knuckles stand: out from the handle (x), at the front of the hand (z). */
const KNUCKLE = { x: 0.03, z: -0.031 };

/**
 * Each pose's bend at each finger's three joints (deg, round the handle toward the palm), index
 * first. `rest` is the hand at ease, loosely open, the fingers only lightly bent, each a
 * little more than the one before it; `fist` closed tight; `point` the index straight out; `rude` the middle finger.
 */
const CURLS: Record<HandPose, [number, number, number][]> = {
  rest: [
    [14, 12, 8],
    [24, 20, 12],
    [30, 24, 14],
    [36, 28, 16],
  ],
  fist: [
    [94, 100, 66],
    [96, 102, 68],
    [96, 102, 68],
    [94, 100, 66],
  ],
  point: [
    [2, 2, 2],
    [96, 102, 68],
    [96, 102, 68],
    [94, 100, 66],
  ],
  rude: [
    [96, 102, 68],
    [2, 2, 2],
    [96, 102, 68],
    [94, 100, 66],
  ],
};

/** The thumb's root (top of the hand, toward the palm and wrist) and its two segments' lengths (m) and thickness. */
const THUMB = { root: [0.016, 0.032, 0.012] as const, len: [0.034, 0.028] as const, r: 0.0128 };
/**
 * Each pose's thumb: the direction of each segment (x toward the palm side, y up, z forward;
 * the palm side's sign is the hand's). Resting it lies forward and a little out from the fingers;
 * in a fist it folds across the front of the first two fingers; for the rude one, lower across them.
 */
const THUMBS: Record<HandPose, [[number, number, number], [number, number, number]]> = {
  rest: [
    [0.55, 0.12, -0.83],
    [0.62, -0.02, -0.78],
  ],
  fist: [
    [0.3, 0.02, -0.95],
    [0.8, -0.35, -0.48],
  ],
  point: [
    [0.3, 0.0, -0.95],
    [0.82, -0.42, -0.4],
  ],
  rude: [
    [0.25, -0.25, -0.93],
    [0.8, -0.55, -0.25],
  ],
};

const UP = new THREE.Vector3(0, 1, 0);

/** A faceted capsule from `a` to `b`, radius `r` (a few faces, as the low-poly style has). */
function segment(a: THREE.Vector3, b: THREE.Vector3, r: number, colour: number): THREE.BufferGeometry {
  const d = new THREE.Vector3().subVectors(b, a);
  const len = d.length();
  const g = new THREE.CapsuleGeometry(r, Math.max(0.001, len - r * 0.6), 2, 6);
  g.applyQuaternion(new THREE.Quaternion().setFromUnitVectors(UP, d.normalize()));
  g.translate((a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2);
  return part(g, colour);
}

/**
 * The hand in a pose, for one side (+1 right, -1 left), in its glove colour (`cuff` the cuff's).
 * The geometry is new each call: the caller shares it (avatarOutfits.ts handGeometries).
 */
export function handShape(colour: number, cuff: number, side: -1 | 1, pose: HandPose): THREE.BufferGeometry {
  const s = side;
  const parts: THREE.BufferGeometry[] = [];
  // The back of the hand: a bevelled block beside the handle, from the knuckles to the wrist.
  parts.push(part(new RoundedBoxGeometry(0.032, 0.088, 0.074, 1, 0.011).translate(s * 0.03, -0.001, 0.009), colour));
  // The fingers: three segments each from its knuckle, bent round the handle at each joint
  // (about the up axis; toward the palm side: -x for the right hand).
  FINGERS.forEach((f, i) => {
    const at = new THREE.Vector3(s * KNUCKLE.x, f.y, KNUCKLE.z);
    let turn = 0;
    // (The little finger a shade lower and the index a shade higher at the tip: a fan.)
    const droop = (i - 1.5) * -0.08;
    CURLS[pose][i].forEach((bend, j) => {
      turn += bend * D;
      const dir = new THREE.Vector3(-s * Math.sin(turn), droop * (j === 0 ? 0 : 1) * 0.3, -Math.cos(turn)).normalize();
      const to = at.clone().addScaledVector(dir, f.len[j]);
      parts.push(segment(at, to, f.r * (j === 2 ? 0.92 : 1), colour));
      at.copy(to);
    });
  });
  // The thumb: from the top of the hand toward the palm side, each segment its pose's way.
  const t = THUMBS[pose];
  const root = new THREE.Vector3(s * THUMB.root[0], THUMB.root[1], THUMB.root[2]);
  // (Its base, hidden in the block, joins it to the hand: a short thicker stub.)
  parts.push(segment(new THREE.Vector3(s * 0.03, 0.022, 0.03), root, THUMB.r * 1.15, colour));
  let at = root;
  t.forEach(([x, y, z], j) => {
    const dir = new THREE.Vector3(-s * x, y, z).normalize();
    const to = at.clone().addScaledVector(dir, THUMB.len[j]);
    parts.push(segment(at, to, THUMB.r * (j ? 0.92 : 1), colour));
    at = to;
  });
  // The cuff: a band at the wrist, angled back and down to meet the sleeve.
  parts.push(part(new THREE.CylinderGeometry(0.024, 0.026, 0.02, 8).scale(0.8, 1, 1.35).rotateX(Math.PI / 2 + 0.4).translate(s * 0.03, -0.008, 0.05), cuff));
  return mergeParts(parts);
}
