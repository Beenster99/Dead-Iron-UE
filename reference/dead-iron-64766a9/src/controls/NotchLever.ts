import * as THREE from 'three';
import { CONFIG } from '../config';
import { clamp } from '../core/math';
import type { TruckState } from '../sim/world';
import { Control, type Pointer } from './Control';

/**
 * A lever with notches (the handbrake, the range lever, the winch lever), built on Workboat
 * World's throttle lever. It pivots about its local X axis: angle 0 upright, positive leaning
 * back (toward +Z, the driver).
 *
 * Grab maths, in the lever's own frame: the lever follows the hand's fore-and-aft travel since
 * the grab, as arc length at the knob (theta = theta0 + dz / length), so it feels like
 * pushing the knob wherever you took hold. Each notch is an angle with a value; the lever
 * snaps into the nearest notch with a click in the hand as it passes one, and sends that
 * notch's value. A sprung lever (the winch) goes back to its home notch when let go.
 */
export interface NotchLeverOptions {
  label: string;
  channel: string;
  length: number;
  /** The notches: angle (rad) and the value sent there, ordered by angle. */
  notches: { angle: number; value: number }[];
  /** The notch it springs back to when let go (sprung levers only). */
  home?: number;
  knobColor: number;
  read: (t: TruckState) => number;
}

export class NotchLever extends Control {
  readonly kind = 'grab' as const;
  readonly label: string;
  private readonly arm = new THREE.Group();
  private theta: number;
  private grabTheta = 0;
  private grabZ = 0;
  private notch: number;
  private readonly min: number;
  private readonly max: number;

  constructor(
    id: string,
    private readonly o: NotchLeverOptions,
  ) {
    super(id, o.channel);
    this.label = o.label;
    this.min = o.notches[0].angle - 0.08;
    this.max = o.notches[o.notches.length - 1].angle + 0.08;
    this.notch = o.home ?? 0;
    this.theta = o.notches[this.notch].angle;
    // (Its knob drawn at CONFIG.controls.knob of its old size; found by a larger unseen shape round
    // the top of the handle. Rod and knob are one mesh: change set 273.)
    const lever = this.solid([
      [new THREE.CylinderGeometry(0.012, 0.015, o.length, 8).translate(0, o.length / 2, 0), 0x8e949a],
      [new THREE.SphereGeometry(0.032 * CONFIG.controls.knob, 12, 8).translate(0, o.length, 0), o.knobColor],
    ]);
    this.arm.add(lever);
    this.arm.rotation.x = this.theta;
    this.root.add(this.arm);
    this.hitObjects.push(lever);
    this.gripMark(this.arm, new THREE.Vector3(0, o.length, 0));
    const G = CONFIG.controls.grab;
    this.grabShape(this.arm, new THREE.CapsuleGeometry(G.lever, o.length * 0.4, 3, 8).translate(0, o.length * 0.78, 0));
  }

  distanceTo(world: THREE.Vector3): number {
    // The upper half of the handle counts.
    const p = this.toLocal(world);
    const dir = new THREE.Vector3(0, Math.cos(this.theta), Math.sin(this.theta));
    const t = clamp(p.dot(dir), this.o.length * 0.45, this.o.length);
    return p.distanceTo(dir.multiplyScalar(t));
  }

  /** Where the desktop mouse has taken the lever, before it is drawn into a notch. */
  private dragTheta = 0;

  grabStart(p: Pointer): void {
    this.held = true;
    this.grabTheta = this.theta;
    this.dragTheta = this.theta;
    this.grabZ = this.toLocal(p.position).z;
  }

  grabMove(p: Pointer): void {
    const dz = this.toLocal(p.position).z - this.grabZ;
    this.setTheta(this.grabTheta + dz / this.o.length);
  }

  grabEnd(_p?: Pointer): void {
    this.held = false;
    this.dragTheta = this.theta;
    if (this.o.home !== undefined) this.setTheta(this.o.notches[this.o.home].angle);
    else this.setTheta(this.o.notches[this.notch].angle);
    this.markPending();
  }

  readonly keyAxes = { x: false, y: true };
  get keyHint(): string {
    return this.o.home !== undefined ? 'W: push (hold)   S: pull back (hold)' : 'W: push forward a notch   S: pull back a notch';
  }

  keyWork(move: { x: number; y: number }, step: { x: number; y: number }, _dt?: number): void {
    // The notches run from forward (the lowest angle) to back. A sprung lever (the winch) is
    // held over while the key is held and goes home when let go; the others move a notch a press.
    const last = this.o.notches.length - 1;
    if (this.o.home !== undefined) {
      const want = Math.max(0, Math.min(last, this.o.home - Math.sign(Math.round(move.y))));
      if (want !== this.notch || this.theta !== this.o.notches[want].angle) this.setTheta(this.o.notches[want].angle);
    } else if (step.y) this.setTheta(this.o.notches[Math.max(0, Math.min(last, this.notch - step.y))].angle);
  }

  nudge(_dx: number, dy: number): void {
    // Mouse down (dy > 0: the screen's y runs down) = pull the lever back toward you, the higher angle.
    // (Where the mouse has taken it is kept unsnapped: drawn into a notch when near one, it still
    // leaves the notch once the mouse has moved it far enough, however slowly.)
    this.dragTheta = clamp(this.dragTheta + dy * 0.006, this.min, this.max);
    this.setTheta(this.dragTheta);
  }

  private nearest(theta: number): number {
    let best = 0;
    this.o.notches.forEach((n, i) => {
      if (Math.abs(n.angle - theta) < Math.abs(this.o.notches[best].angle - theta)) best = i;
    });
    return best;
  }

  private setTheta(raw: number): void {
    this.theta = clamp(raw, this.min, this.max);
    // Drawn where the hand has it, but pulled into the nearest notch when close to it.
    const n = this.nearest(this.theta);
    const na = this.o.notches[n].angle;
    if (Math.abs(this.theta - na) < 0.1) this.theta = na;
    this.arm.rotation.x = this.theta;
    if (n !== this.notch) {
      this.notch = n;
      this.ctx?.haptic(0.8, 35);
      this.ctx?.emit(this.channel, this.o.notches[n].value);
    }
  }

  sync(state: TruckState): void {
    if (this.held) return;
    const v = this.o.read(state);
    const n = this.o.notches.findIndex((x) => x.value === v);
    if (n < 0 || this.awaiting(n === this.notch)) return;
    this.notch = n;
    this.theta = this.o.notches[n].angle;
    this.arm.rotation.x = this.theta;
  }
}
