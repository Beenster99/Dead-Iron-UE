import * as THREE from 'three';
import { CONFIG } from '../config';

const euler = new THREE.Euler(0, 0, 0, 'YXZ');
const tilt = new THREE.Quaternion();
const tiltP = new THREE.Quaternion();

/** Critically damped second-order follower: x'' = w^2 (target - x) - 2 w x'. */
class Follower {
  x = 0;
  v = 0;
  step(target: number, omega: number, dt: number): number {
    // Substep so that omega*h stays small whatever the frame time (stable, accurate).
    const n = Math.max(1, Math.ceil((omega * dt) / 0.2));
    const h = dt / n;
    for (let i = 0; i < n; i++) {
      this.v += (omega * omega * (target - this.x) - 2 * omega * this.v) * h;
      this.x += this.v * h;
    }
    return this.x;
  }
  reset(x: number): void {
    this.x = x;
    this.v = 0;
  }
}

/** A smooth limit: x itself while small, easing to +-m as it grows (no stop, no kink). */
const soft = (x: number, m: number): number => m * Math.tanh(x / m);

/**
 * How her motion reaches your eyes in the seat (owner, Nov 2026: "you should be fixed in the
 * cabin with ... your body and your neck providing a bit of the dampening"; the cab had been
 * moving too much around the player). After Workboat World's newer motion model (its
 * `next` branch, player/comfort.ts: bounded, where the first one scaled all motion down).
 *
 * You are fixed in the cab. Sitting in it, your body and neck keep your head a little
 * steadier than the seat:
 *   - tilt: your head would stay upright in the world, but it leans at most about
 *     `body.leanDeg` from the cab's upright: a small rock or jolt is soaked up, anything
 *     bigger carries you with it, the limit coming on smoothly;
 *   - bounce: the seat and your spine take up at most about `body.heaveM` of her bounce,
 *     measured from a slow reference (a hill isn't a bounce);
 *   - both through a critically damped spring-damper (`body.tau`), so nothing jerks.
 * So the cab can never move round you by more than those few degrees and centimetres.
 * Her heading is always followed exactly. Only the eyes are steadied: your hands (and the
 * wheel and levers in them) stay fixed to the truck.
 *
 * `coupling`: 0 as above, 1 rigid to the cab; in between a blend (the desktop eases to
 * rigid while the pointer is on a control, so it holds still to click).
 */
export class RideComfort {
  private readonly roll = new Follower();
  private readonly pitch = new Follower();
  private readonly height = new Follower();
  private refHeight = 0;
  private needsReset = true;
  private lastEye = NaN;

  /** Boarding: the filters start from her attitude as it is. */
  reset(): void {
    this.needsReset = true;
  }

  /**
   * @param coupling 0..1: 1 rigid to the cab, 0 your body's damping
   * @param seatWorld her world orientation
   * @param eyeY      world height of the driver's eye on her
   * @param outQ      the head's rotation relative to the seat
   * @returns the world-vertical offset of the eye relative to the seat (m)
   */
  update(dt: number, coupling: number, seatWorld: THREE.Quaternion, eyeY: number, outQ: THREE.Quaternion): number {
    const cfg = CONFIG.truck.ride;
    const B = cfg.body;
    euler.setFromQuaternion(seatWorld, 'YXZ');
    const sPitch = euler.x;
    const sRoll = euler.z;
    // A jump in where the seat is (she was put somewhere): not her motion, so start afresh.
    if (Math.abs(eyeY - this.lastEye) > B.jumpM) this.needsReset = true;
    this.lastEye = eyeY;
    const c = Math.min(1, Math.max(0, coupling));
    if (this.needsReset || c >= 0.999) {
      this.needsReset = false;
      this.roll.reset(0);
      this.pitch.reset(0);
      this.height.reset(0);
      this.refHeight = eyeY;
      if (c >= 0.999) {
        outQ.identity();
        return 0;
      }
    }
    // Your lean against hers: toward upright in the world, as far as your body allows.
    const L = (B.leanDeg * Math.PI) / 180;
    const omega = 1 / B.tau;
    const r = this.roll.step(soft(-sRoll, L), omega, dt);
    const p = this.pitch.step(soft(-sPitch, L), omega, dt);
    // Bounce, from a slowly following reference, as far as the seat and your spine give.
    this.refHeight += (eyeY - this.refHeight) * Math.min(1, dt / cfg.heaveReference);
    const y = this.height.step(soft(this.refHeight - eyeY, B.heaveM), omega, dt);
    // Her tilt undone, hers plus your lean put on; blended toward rigid by the coupling.
    const k = 1 - c;
    euler.set(sPitch, 0, sRoll, 'YXZ');
    tilt.setFromEuler(euler);
    euler.set(sPitch + k * p, 0, sRoll + k * r, 'YXZ');
    tiltP.setFromEuler(euler);
    outQ.copy(tilt).invert().multiply(tiltP);
    return k * y;
  }
}
