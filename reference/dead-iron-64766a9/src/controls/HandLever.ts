import * as THREE from 'three';
import { CONFIG } from '../config';
import type { TruckState } from '../sim/world';
import { Control, type Pointer } from './Control';

/**
 * A small lever worked by hand on the engine: the lift pump's priming lever and the injection
 * pump's stop lever. `root` is at the pivot; the arm lies along the root's -x at rest and
 * swings down about its z axis, up to `max` rad. Grip it and it follows the hand.
 *
 * What moving it does is the owner's (`onMove`): it is told how far the handle went down and
 * how far it moved at all, as fractions of the full swing. Where it lies when nobody holds it,
 * and how far it can be moved at all (a seized lever only gives a little), come from the
 * truck's state.
 *
 * Desktop: a click puts a hand on it, which then works it steadily up and down until the next
 * click (`keyWork`).
 */
export interface HandLeverOptions {
  /** The arm's length to the knob (m), and the knob's colour. */
  length: number;
  color: number;
  /** The full swing (rad). */
  max: number;
  /** Where it lies when let go, 0..1 of the swing. */
  rest: (t: TruckState) => number;
  /** How far it can be moved now, as [from, to] in 0..1 of the swing. */
  travel: (t: TruckState) => [number, number];
  /** It moved: `down` and `moved` in fractions of the full swing (both >= 0). */
  onMove: (down: number, moved: number, emit: (channel: string, value: number) => void) => void;
  /** Strokes a second when worked on desktop. */
  deskRate: number;
}

export class HandLever extends Control {
  readonly kind = 'grab' as const;
  private readonly arm = new THREE.Group();
  /** Where the lever is, 0..1 of its swing. */
  private at = 0;
  private limit: [number, number] = [0, 1];
  private deskPhase = 0;
  private readonly knob: THREE.Vector3;

  constructor(
    id: string,
    channel: string,
    readonly label: string,
    private readonly o: HandLeverOptions,
  ) {
    super(id, channel);
    // (Rod and knob one mesh: change set 273.)
    const lever = this.solid([
      [new THREE.CylinderGeometry(0.009, 0.011, o.length, 6).rotateZ(Math.PI / 2).translate(-o.length / 2, 0, 0), 0x8a8d8f],
      [new THREE.SphereGeometry(0.024 * CONFIG.controls.knob, 8, 6).translate(-o.length, 0, 0), o.color],
    ]);
    // A fat, unseen handle for the desktop reticle.
    const hit = new THREE.Mesh(new THREE.BoxGeometry(o.length + 0.05, 0.07, 0.07).translate(-o.length / 2, 0, 0), new THREE.MeshBasicMaterial({ visible: false }));
    this.arm.add(lever, hit);
    this.root.add(this.arm);
    this.hitObjects.push(hit);
    this.knob = new THREE.Vector3(-o.length, 0, 0);
  }

  distanceTo(world: THREE.Vector3): number {
    return this.arm.worldToLocal(world.clone()).distanceTo(this.knob);
  }

  private move(to: number): void {
    const next = Math.min(this.limit[1], Math.max(this.limit[0], to));
    // What was asked for counts as work on a lever that won't go (pushing against the rust).
    const asked = Math.min(1, Math.max(0, to));
    const moved = Math.abs(asked - this.wanted);
    const down = Math.max(0, next - this.at);
    this.wanted = asked;
    this.at = next;
    this.arm.rotation.z = this.at * this.o.max;
    if ((down > 0 || moved > 0) && this.ctx) this.o.onMove(down, moved, (c, v) => this.ctx?.emit(c, v));
  }
  private wanted = 0;

  grabStart(p: Pointer): void {
    this.held = true;
    this.wanted = this.at;
    this.grabMove(p);
  }

  grabMove(p: Pointer): void {
    const l = this.toLocal(p.position);
    this.move(Math.atan2(-l.y, -l.x) / this.o.max);
  }

  grabEnd(): void {
    this.held = false;
    this.deskPhase = 0;
  }

  /** Desktop: with a hand on it, it is worked steadily. */
  keyWork(_move: { x: number; y: number }, _step: { x: number; y: number }, dt: number): void {
    this.deskPhase += dt * this.o.deskRate * Math.PI * 2;
    this.move((1 - Math.cos(this.deskPhase)) / 2);
  }

  get keyHint(): string {
    return 'working it; click again to let go';
  }

  sync(state: TruckState): void {
    this.limit = this.o.travel(state);
    if (this.held) return;
    const rest = Math.min(this.limit[1], Math.max(this.limit[0], this.o.rest(state)));
    this.at += (rest - this.at) * 0.3;
    this.wanted = this.at;
    this.arm.rotation.z = this.at * this.o.max;
  }
}
