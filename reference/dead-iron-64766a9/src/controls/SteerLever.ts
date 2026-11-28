import * as THREE from 'three';
import { CONFIG } from '../config';
import { clamp } from '../core/math';
import type { TruckState } from '../sim/world';
import { Control, type Pointer } from './Control';

/**
 * One of a tracked vehicle's two STEERING LEVERS (change set 220; the owner: "get rid of the
 * tiller steering and implement the two levers steering"). A tall lever standing up from the
 * floor in front of the driver's knee, a grip on its top; pulled back, it slows its own track
 * (sim/vehicle.ts), so she turns to its side; both pulled together brake her.
 *
 * Built as the notch lever (NotchLever.ts): it pivots about its local X axis, angle 0 upright,
 * positive leaning back toward the driver. But it has no notches: it is sent as a smooth 0
 * (forward) .. 1 (right back), follows the hand's fore-and-aft travel since the grab, and is
 * SPRUNG: let go, it goes forward again (as a real tank's laterals are). On desktop the mouse
 * held on it pulls it (moving the mouse down = back), S holds it back; the keys A / D (and a
 * controller's stick) steer by moving the two levers without a hand on them (App, `steer`).
 *
 * Value on its channel (`leverL` / `leverR`): 0..1.
 */
export class SteerLever extends Control {
  readonly kind = 'grab' as const;
  readonly label: string;
  private readonly arm = new THREE.Group();
  /** How far back it is, 0..1. */
  private pull = 0;
  private grabPull = 0;
  private grabZ = 0;
  private lastSent = 0;
  /** The angles forward (rest) and right back (rad). */
  private readonly rest: number;
  private readonly back: number;

  constructor(
    id: string,
    channel: 'leverL' | 'leverR',
    private readonly length: number,
    private readonly side: 0 | 1,
  ) {
    super(id, channel);
    const L = CONFIG.controls.steerLever;
    this.rest = L.rest;
    this.back = L.back;
    this.label = side === 0 ? 'Left steering lever: pull back to turn left (both back: brake)' : 'Right steering lever: pull back to turn right (both back: brake)';
    // A steel rod, a boot at its foot, and a black rubber grip across its top.
    // (All one mesh: change set 273.)
    const lever = this.solid([
      [new THREE.CylinderGeometry(0.013, 0.017, length, 8).translate(0, length / 2, 0), 0x8e949a],
      [new THREE.CylinderGeometry(0.03, 0.045, 0.07, 10).translate(0, 0.035, 0), 0x1d1e1f],
      [new THREE.CylinderGeometry(0.019, 0.019, L.grip, 10).rotateZ(Math.PI / 2).translate(0, length, 0), 0x1a1b1d],
    ]);
    this.arm.add(lever);
    this.arm.rotation.x = this.rest;
    this.root.add(this.arm);
    this.hitObjects.push(lever);
    const G = CONFIG.controls.grab;
    this.grabShape(this.arm, new THREE.CapsuleGeometry(G.lever, length * 0.4, 3, 8).translate(0, length * 0.78, 0));
  }

  private angle(): number {
    return this.rest + (this.back - this.rest) * this.pull;
  }

  distanceTo(world: THREE.Vector3): number {
    // The upper part of the lever counts (as a notch lever's).
    const p = this.toLocal(world);
    const a = this.angle();
    const dir = new THREE.Vector3(0, Math.cos(a), Math.sin(a));
    const t = clamp(p.dot(dir), this.length * 0.5, this.length);
    return p.distanceTo(dir.multiplyScalar(t));
  }

  /** (The hand on its grip, as it leans.) */
  grabPoint(out: THREE.Vector3): THREE.Vector3 {
    const a = this.angle();
    return this.root.localToWorld(out.set(0, Math.cos(a) * this.length, Math.sin(a) * this.length));
  }

  grabStart(p: Pointer): void {
    this.held = true;
    this.grabPull = this.pull;
    this.grabZ = this.toLocal(p.position).z;
  }

  grabMove(p: Pointer): void {
    // (Its travel at the grip, as arc length: the hand's fore-and-aft movement since it took hold.)
    const dz = this.toLocal(p.position).z - this.grabZ;
    this.set(this.grabPull + dz / (this.length * (this.back - this.rest)));
  }

  grabEnd(_p?: Pointer): void {
    this.held = false;
    // Sprung: let go, it goes forward.
    this.set(0);
    this.markPending();
  }

  readonly keyAxes = { x: false, y: true };
  get keyHint(): string {
    return 'S: pull it back (hold)';
  }

  keyWork(move: { x: number; y: number }, _step: { x: number; y: number }, dt = 1 / 60): void {
    // S (back) pulls it toward you at a steady rate while held; let go, it goes forward again.
    // (Where the mouse has put it, it stays while the hand is on it.)
    const rate = CONFIG.desktop.keySteerRate;
    if (move.y < 0) {
      this.byKey = true;
      this.set(this.pull + rate * dt);
    } else if (this.byKey) {
      this.set(this.pull - rate * 2 * dt);
      if (this.pull === 0) this.byKey = false;
    }
  }
  private byKey = false;

  nudge(_dx: number, dy: number): void {
    // Mouse down (dy > 0: the screen's y runs down) = pull it back toward you.
    this.set(this.pull + dy * CONFIG.controls.steerLever.mouse);
  }

  private set(raw: number): void {
    const next = clamp(raw, 0, 1);
    // A knock in the hand at each end of its travel.
    if (next !== this.pull && (next === 0 || next === 1)) this.ctx?.haptic(0.6, 30);
    this.pull = next;
    this.arm.rotation.x = this.angle();
    if (Math.abs(next - this.lastSent) > 0.01 || (next !== this.lastSent && (next === 0 || next === 1))) {
      this.lastSent = next;
      this.ctx?.emit(this.channel, next);
    }
  }

  sync(state: TruckState): void {
    if (this.held) return;
    const v = state.levers?.[this.side] ?? 0;
    if (this.awaiting(Math.abs(v - this.pull) < 0.02)) return;
    this.pull = v;
    this.lastSent = v;
    this.arm.rotation.x = this.angle();
  }
}
