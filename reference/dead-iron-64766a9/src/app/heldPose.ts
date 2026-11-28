import * as THREE from 'three';
import type { PlayerPose } from '../sim/world';

/**
 * Where another player holds a thing in a hand (`hand` 1 right, 0 left), from their pose: a VR
 * player's hand, as it is turned; a desktop player has no hands to send, so it is out in front of
 * them to that side at chest height, as their own view shows it (app/toolkit.ts), turned the way
 * they look. (It was put just under their head, which drew it inside their body: the owner, 19
 * Nov 2026, "can't see the hand tools of MP players".)
 */
export function heldPose(pose: PlayerPose | null | undefined, hand: number, out: { pos: THREE.Vector3; quat: THREE.Quaternion }, ahead = 0.45): boolean {
  if (!pose) return false;
  const at = hand ? pose.right : pose.left;
  const q = hand ? pose.rightQ : pose.leftQ;
  const h = pose.head;
  if (at) {
    out.pos.set(at[0], at[1], at[2]);
    if (q) out.quat.set(q[0], q[1], q[2], q[3]);
    else out.quat.set(h[3], h[4], h[5], h[6]);
    return true;
  }
  // Desktop: turned only about the upright (as their figure is), so it does not swing up and down with their gaze.
  out.quat.set(h[3], h[4], h[5], h[6]);
  const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(out.quat);
  const yaw = Math.atan2(-fwd.x, -fwd.z);
  out.quat.setFromAxisAngle(new THREE.Vector3(0, 1, 0), yaw);
  out.pos.set(hand ? 0.26 : -0.26, -0.48, -ahead).applyQuaternion(out.quat).add(new THREE.Vector3(h[0], h[1], h[2]));
  return true;
}
