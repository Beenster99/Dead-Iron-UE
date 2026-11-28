import * as THREE from 'three';
import { CONFIG } from '../config';
import { clamp } from '../core/math';
import type { TruckState } from '../sim/world';
import { Control, type Pointer } from './Control';

/**
 * A car's handbrake (owner, 27 Nov 2026: "make the handbrake on the scouts more like a car
 * handbrake"): a lever lying along the tunnel between the seats, hinged at its back end, its
 * grip forward with the release button in its tip. Pulled UP it rides over a ratchet's teeth,
 * a click at each, and holds at the last; the further up, the harder the rear brakes are on
 * (the value sent is the share of its travel, `teeth` steps: sim/vehicle.ts `handPull`,
 * `CONFIG.truck.brakes.bite`). It only goes down with the button held in: VR, the thumb's
 * face button (A / X) while the grip holds it; desktop, the button is pressed for you when
 * the mouse or W lets it down.
 *
 * It pivots about its local X axis: the arm is drawn along -z (forward) and `theta` lifts its
 * front, 0 flat. Settings `CONFIG.controls.carHandbrake`.
 */
export class CarHandbrake extends Control {
  readonly kind = 'grab' as const;
  readonly label = 'Handbrake: pull UP (VR: A / X is its button, to let it down)';
  /** The hand's thumb button is this lever's release, not its usual job, while it holds it. */
  override readonly usesThumb = true;
  private readonly arm = new THREE.Group();
  private readonly length: number;
  private theta: number;
  /** The tooth the pawl is in (0 = all the way down: off). */
  private tooth = 0;
  private grabTheta = 0;
  private grabHand = 0;
  /** Desktop: where the mouse has taken it, before the pawl. */
  private dragTheta = 0;
  private readonly local = new THREE.Vector3();

  constructor(id: string, length: number) {
    super(id, 'handbrake');
    this.length = length;
    const H = CONFIG.controls.carHandbrake;
    this.theta = H.rest;
    // The bar, the grip over its front, and the button in its tip: one mesh (change set 273).
    const grip = H.grip;
    this.arm.add(
      this.solid([
        [new THREE.BoxGeometry(0.022, 0.026, length - grip).translate(0, 0, -(length - grip) / 2), 0x8e949a],
        [new THREE.CylinderGeometry(0.017, 0.015, grip, 10).rotateX(Math.PI / 2).translate(0, 0.004, -length + grip / 2), 0x2a2b2c],
        [new THREE.CylinderGeometry(0.008, 0.008, 0.014, 8).rotateX(Math.PI / 2).translate(0, 0.004, -length - 0.004), 0xb8bcc0],
      ]),
    );
    this.arm.rotation.x = this.theta;
    this.root.add(this.arm);
    this.hitObjects.push(this.arm.children[0]);
    this.gripMark(this.arm, new THREE.Vector3(0, 0.004, -length + grip / 2));
    this.grabShape(this.arm, new THREE.CapsuleGeometry(CONFIG.controls.grab.lever, grip, 3, 8).rotateX(Math.PI / 2).translate(0, 0, -length + grip / 2));
  }

  /** The lever's angle at tooth `n`. */
  private angleOf(n: number): number {
    const H = CONFIG.controls.carHandbrake;
    return H.rest + ((H.top - H.rest) * n) / H.teeth;
  }

  /** The highest tooth at or below `theta`. */
  private toothAt(theta: number): number {
    const H = CONFIG.controls.carHandbrake;
    return clamp(Math.floor(((theta - H.rest) / (H.top - H.rest)) * H.teeth + 1e-6), 0, H.teeth);
  }

  distanceTo(world: THREE.Vector3): number {
    // Along the grip, its front `grip` of the bar.
    const p = this.toLocal(world, this.local);
    const c = Math.cos(this.theta);
    const s = Math.sin(this.theta);
    // (The arm's forward direction is (0, s, -c).)
    const along = clamp(p.y * s - p.z * c, this.length - CONFIG.controls.carHandbrake.grip, this.length);
    const dy = p.y - along * s;
    const dz = p.z + along * c;
    return Math.sqrt(p.x * p.x + dy * dy + dz * dz);
  }

  /** The angle the hand is at, seen from the hinge (lifting its front is +). */
  private handAngle(p: Pointer): number {
    const l = this.toLocal(p.position, this.local);
    return Math.atan2(l.y, -l.z);
  }

  grabStart(p: Pointer): void {
    this.held = true;
    this.grabTheta = this.theta;
    this.grabHand = this.handAngle(p);
  }

  grabMove(p: Pointer): void {
    this.move(this.grabTheta + this.handAngle(p) - this.grabHand, !!p.thumb);
  }

  grabEnd(_p?: Pointer): void {
    this.held = false;
    // Let go, it drops onto the tooth below it.
    this.move(this.angleOf(this.tooth), false);
    this.dragTheta = this.theta;
    this.markPending();
  }

  /**
   * The lever where the hand would take it. Without the button the pawl stops it going down
   * past its tooth (it rides up over the teeth, a click at each); with it, it goes where it is put.
   */
  private move(want: number, button: boolean): void {
    const H = CONFIG.controls.carHandbrake;
    const lo = button ? H.rest : this.angleOf(this.tooth);
    this.theta = clamp(want, lo, H.top);
    this.arm.rotation.x = this.theta;
    const n = this.toothAt(this.theta);
    if (n !== this.tooth && (button || n > this.tooth)) {
      if (n > this.tooth) this.ctx?.haptic(0.35, 12);
      this.tooth = n;
      this.ctx?.emit(this.channel, n / H.teeth);
    }
  }

  readonly keyAxes = { x: false, y: true };
  get keyHint(): string {
    return 'S: pull up a click   W: button in, down a click';
  }

  keyWork(_move: { x: number; y: number }, step: { x: number; y: number }): void {
    if (!step.y) return;
    const n = clamp(this.tooth - step.y, 0, CONFIG.controls.carHandbrake.teeth);
    this.move(this.angleOf(n), true);
    this.dragTheta = this.theta;
    this.markPending();
  }

  nudge(_dx: number, dy: number): void {
    // Mouse up (dy < 0) pulls it up; down lets it down (the button pressed for you).
    this.dragTheta = clamp(this.dragTheta - dy * CONFIG.controls.carHandbrake.mouse, CONFIG.controls.carHandbrake.rest, CONFIG.controls.carHandbrake.top);
    this.move(this.dragTheta, true);
    this.markPending();
  }

  sync(state: TruckState): void {
    if (this.held) return;
    const H = CONFIG.controls.carHandbrake;
    const pull = state.handbrake ? (state.handPull ?? 1) : 0;
    const n = Math.round(pull * H.teeth);
    if (this.awaiting(n === this.tooth)) return;
    this.tooth = n;
    this.theta = this.angleOf(n);
    this.dragTheta = this.theta;
    this.arm.rotation.x = this.theta;
  }
}
