import * as THREE from 'three';
import { CONFIG } from '../config';
import { clamp, len2 } from '../core/math';
import type { TruckState } from '../sim/world';
import { Control, type Pointer } from './Control';

/**
 * The steering wheel (from Workboat World's). It turns about its local Z axis, which points
 * at the driver; the rim lies in the local X-Y plane.
 *
 * Grab maths, in the wheel's own frame: each holding hand's angle round the hub is
 * phi = atan2(y, x). Every frame the wheel turns by the change in phi (wrapped to +-pi),
 * shared between the hands holding it, so it can be turned hand over hand, one- or
 * two-handed, smoothly, and the wheel is drawn from the hand directly (no round trip). It
 * stops hard at the lock (half the lock-to-lock turns each way), with a bump in the hand.
 *
 * Value: steer -1 (full left) .. +1 (full right). Clockwise as the driver sees it (a negative
 * rotation about +Z) is right.
 */
export class Wheel extends Control {
  readonly kind = 'grab' as const;
  readonly label = 'Steering wheel';
  readonly multiGrab = true;
  private readonly spinner = new THREE.Group();
  private readonly maxAngle: number;
  private angle = 0;
  /** Each holding hand's last angle round the hub, by its pointer (one per hand, kept across frames). */
  private readonly prev = new Map<Pointer, number>();
  private grabs = 0;
  private lastSent = 0;
  private clickAccum = 0;

  constructor(
    id: string,
    private readonly radius: number,
    turnsLockToLock: number,
  ) {
    super(id, 'steer');
    this.maxAngle = turnsLockToLock * Math.PI;
    const R = radius;
    // A thin black rim on three flat spokes, a boss with the horn push in its middle, and a
    // small pale knob on the rim so you can see where straight ahead is.
    // (All one mesh, one draw call: change set 273. It was seven. Each spoke starts inside the
    // boss, not at its middle: one mesh, their faces met there and flickered.)
    const knobAt = new THREE.Vector3(R * 0.7071, R * 0.7071, 0.022);
    const wheel = this.solid([
      [new THREE.TorusGeometry(R, 0.017, 6, 26), 0x1a1b1d],
      ...[0, 1, 2].map((i) => [new THREE.BoxGeometry(0.032, R - 0.04, 0.012).translate(0, (R + 0.04) / 2, -0.012).rotateZ((i / 3) * Math.PI * 2 + Math.PI), 0x1a1b1d] as const),
      [new THREE.CylinderGeometry(0.05, 0.058, 0.045, 12).rotateX(Math.PI / 2).translate(0, 0, -0.01), 0x232527],
      [new THREE.CylinderGeometry(0.028, 0.028, 0.012, 10).rotateX(Math.PI / 2).translate(0, 0, 0.018), 0x8a7340],
      [new THREE.SphereGeometry(0.02, 8, 6).translate(knobAt.x, knobAt.y, knobAt.z), 0xd8c48a],
    ]);
    this.spinner.add(wheel);
    this.root.add(this.spinner);
    this.hitObjects.push(wheel);
    // (The hand on the rim, at the knob: it goes round with the wheel.)
    this.gripMark(this.spinner, knobAt);
  }

  distanceTo(world: THREE.Vector3): number {
    const l = this.toLocal(world);
    return len2(len2(l.x, l.y) - this.radius, l.z);
  }

  private handAngle(p: Pointer): number {
    const l = this.toLocal(p.position);
    return Math.atan2(l.y, l.x);
  }

  grabStart(p: Pointer): void {
    this.held = true;
    this.grabs++;
    this.prev.set(p, this.handAngle(p));
  }

  grabMove(p: Pointer): void {
    const phi = this.handAngle(p);
    const before = this.prev.get(p) ?? phi;
    this.prev.set(p, phi);
    let d = phi - before;
    d = Math.atan2(Math.sin(d), Math.cos(d));
    this.turn(d / Math.max(1, this.grabs));
  }

  grabEnd(p: Pointer): void {
    this.prev.delete(p);
    this.grabs = Math.max(0, this.grabs - 1);
    if (this.grabs === 0) {
      this.held = false;
      this.prev.clear();
      this.markPending();
    }
  }

  readonly keyAxes = { x: true, y: false };
  get keyHint(): string {
    return 'A / D: turn it';
  }

  keyWork(move: { x: number; y: number }, _step: { x: number; y: number }, dt: number): void {
    // D (right) turns it clockwise, as the driver sees it.
    this.turn(-move.x * CONFIG.desktop.sticky.wheelTurnRate * this.maxAngle * dt);
  }

  nudge(dx: number): void {
    // Mouse right = clockwise = right.
    this.turn(-dx * 0.012);
  }

  private turn(d: number): void {
    const next = clamp(this.angle + d, -this.maxAngle, this.maxAngle);
    const moved = next - this.angle;
    if (next !== this.angle && Math.abs(next) === this.maxAngle) this.ctx?.haptic(0.8, 40); // at the lock
    this.angle = next;
    this.spinner.rotation.z = this.angle;
    // A light tick every 30 degrees (the spokes going past your hand).
    this.clickAccum += Math.abs(moved);
    if (this.clickAccum > Math.PI / 6) {
      this.clickAccum = 0;
      this.ctx?.haptic(0.15, 10);
    }
    const steer = -this.angle / this.maxAngle;
    if (Math.abs(steer - this.lastSent) > 0.003) {
      this.lastSent = steer;
      this.ctx?.emit(this.channel, steer);
    }
  }

  sync(state: TruckState): void {
    if (this.held) return;
    const steer = state.steer;
    if (this.awaiting(Math.abs(steer + this.angle / this.maxAngle) < 0.01)) return;
    this.angle = -steer * this.maxAngle;
    this.spinner.rotation.z = this.angle;
    this.lastSent = steer;
  }
}
