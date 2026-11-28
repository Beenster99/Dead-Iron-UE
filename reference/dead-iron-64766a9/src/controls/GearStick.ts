import * as THREE from 'three';
import { CONFIG } from '../config';
import type { TruckState } from '../sim/world';
import { Control, type Pointer } from './Control';

/**
 * The gear stick in its H-gate (owner). A ball joint: across the gate it leans `plane` rad a
 * plane (left: R; middle: 1 and 2; right of it: 3 and 4; then 5 and 6 on a box that has
 * them: each kind her own number of gears, `gearbox.gears`), along a plane `depth` rad forward
 * or back. The gate's rules (hGate): across only in the neutral crossway, fore and aft only
 * in a plane and only to a slot it has (R only forward; a lone fifth only forward); a gear is
 * in past 70 % of the slot, with a click in the hand.
 *
 * Grab maths, in the stick's own frame: the hand's travel since the grab, as arc length at
 * the knob, moves the stick across and along; the gate constrains it.
 */
type Slots = Record<number, { plane: number; depth: number }>;

/** Where each gear is in the gate of a box with `forward` gears: R left and forward; then the gears in pairs, odd forward and even back, a plane each, left to right. */
export function gearSlots(forward: number): Slots {
  const s: Slots = { [-1]: { plane: -1, depth: 1 }, 0: { plane: 0, depth: 0 } };
  for (let g = 1; g <= forward; g++) s[g] = { plane: Math.floor((g - 1) / 2), depth: g % 2 ? 1 : -1 };
  return s;
}

/** The gate's pattern in words: "R | 1 2 | 3 4 | 5 6". */
export function gatePattern(forward: number): string {
  const planes = ['R'];
  for (let g = 1; g <= forward; g += 2) planes.push(g + 1 <= forward ? `${g} ${g + 1}` : `${g}`);
  return planes.join(' | ');
}

/**
 * The H-gate's rules for a stick being moved: across only in the neutral crossway (from R's
 * plane to the last), fore and aft only in a plane and only to a slot it has; a gear is in
 * past `engage` of the way.
 */
/** How near a plane (in planes) the stick must be, coming out of the crossway, to go into it: anything short of halfway to the next. */
const GATE_CATCH = 0.42;

export function hGate(prev: { plane: number; depth: number }, want: { plane: number; depth: number }, slots: Slots = gearSlots(4)): { plane: number; depth: number; gear: number } {
  const engage = 0.7;
  const last = Math.max(...Object.values(slots).map((s) => s.plane));
  let { plane, depth } = prev;
  const inCross = Math.abs(depth) < 0.2;
  if (inCross) plane = Math.max(-1, Math.min(last, want.plane));
  const nearest = Math.round(plane);
  // Out of the crossway the stick falls into the nearest plane: within `catch` of a plane (a
  // spring in the gate). It was 0.25 of a plane, which on a car's short stick (the Scout's: a
  // plane is under 5 cm of hand) left a pull straight back from third that drifted 1.2 cm
  // sideways stuck in neutral (owner, 19 Nov 2026: "struggles really to get into fourth gear").
  if (Math.abs(plane - nearest) < GATE_CATCH) {
    plane = inCross ? plane : nearest;
    const has = (d: number): boolean => Object.entries(slots).some(([g, s]) => Number(g) !== 0 && s.plane === nearest && s.depth === d);
    depth = Math.max(has(-1) ? -1 : 0, Math.min(has(1) ? 1 : 0, want.depth));
    if (Math.abs(depth) >= 0.2) plane = nearest;
  } else depth = 0;
  let gear = 0;
  if (Math.abs(depth) >= engage) {
    for (const [g, slot] of Object.entries(slots)) if (Number(g) !== 0 && slot.plane === nearest && slot.depth === Math.sign(depth)) gear = Number(g);
  }
  return { plane, depth, gear };
}

export class GearStick extends Control {
  readonly kind = 'grab' as const;
  readonly label: string;
  /** Where each of her gears is in the gate, and the last plane across. */
  private readonly slots: Slots;
  private readonly lastPlane: number;
  private readonly arm = new THREE.Group();
  private place = { plane: 0, depth: 0 };
  private grabPlace = { plane: 0, depth: 0 };
  private grabLocal = new THREE.Vector3();
  private gear = 0;

  constructor(
    id: string,
    readonly length: number,
    readonly planeAngle: number,
    readonly depthAngle: number,
    /** How many forward gears her box has (4, 5 or 6). */
    forward = 4,
  ) {
    super(id, 'gear');
    this.slots = gearSlots(forward);
    this.lastPlane = Math.floor((forward - 1) / 2);
    this.label = `Gear stick (H: ${gatePattern(forward)})`;

    // (The knob drawn at CONFIG.controls.gearKnob of its old size, a real gear knob's; found by a
    // generous unseen shape round the top of the stick, and taken by a hand anywhere near the
    // top of it: `distanceTo`.)
    // (Rod and knob one mesh: change set 273.)
    const stick = this.solid([
      [new THREE.CylinderGeometry(0.012, 0.016, length, 8).translate(0, length / 2, 0), 0x8e949a],
      [new THREE.SphereGeometry(0.036 * CONFIG.controls.gearKnob, 12, 8).translate(0, length, 0), 0x14161a],
    ]);
    this.arm.add(stick);
    this.root.add(this.arm);
    this.hitObjects.push(stick);
    this.gripMark(this.arm, new THREE.Vector3(0, length, 0));
    const G = CONFIG.controls.grab;
    this.grabShape(this.arm, new THREE.CapsuleGeometry(G.gear, G.gearAlong, 3, 8).translate(0, length - G.gearAlong / 2, 0));
    this.draw();
  }

  /** The stick's direction from the ball joint for a place in the gate. */
  dir(plane: number, depth: number): THREE.Vector3 {
    const ax = plane * this.planeAngle;
    const az = -depth * this.depthAngle;
    return new THREE.Vector3(Math.sin(ax), Math.cos(ax) * Math.cos(az), Math.cos(ax) * Math.sin(az)).normalize();
  }

  private draw(): void {
    this.arm.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), this.dir(this.place.plane, this.place.depth));
  }

  distanceTo(world: THREE.Vector3): number {
    // A hand anywhere along the top of the stick (`grab.gearAlong` down from the knob) has it.
    const p = this.toLocal(world);
    const dir = this.dir(this.place.plane, this.place.depth);
    const t = Math.min(this.length, Math.max(this.length - CONFIG.controls.grab.gearAlong, p.dot(dir)));
    return p.distanceTo(dir.multiplyScalar(t));
  }

  grabStart(p: Pointer): void {
    this.held = true;
    this.grabPlace = { ...this.place };
    this.grabLocal = this.toLocal(p.position);
  }

  grabMove(p: Pointer): void {
    const d = this.toLocal(p.position).sub(this.grabLocal);
    // Hand travel at the knob, as plane and depth units.
    const want = {
      plane: this.grabPlace.plane + d.x / (this.length * Math.sin(this.planeAngle)),
      depth: this.grabPlace.depth - d.z / (this.length * Math.sin(this.depthAngle)),
    };
    this.move(want);
  }

  grabEnd(_p?: Pointer): void {
    this.held = false;
    // It settles in its slot (or in the crossway, in neutral).
    const s = this.slots[this.gear] ?? this.slots[0];
    this.place = this.gear === 0 ? { plane: Math.round(this.place.plane), depth: 0 } : { ...s };
    this.draw();
    this.markPending();
  }

  readonly keyAxes = { x: true, y: true };
  get keyHint(): string {
    return 'W / S: a slot forward / back   A / D: across (in neutral)';
  }

  keyWork(_move: { x: number; y: number }, step: { x: number; y: number }, _dt?: number): void {
    // A slot a press: W forward, S back (through neutral); A / D across the crossway, only in
    // neutral, as the gate allows (hGate).
    if (step.y) this.move({ plane: Math.round(this.place.plane), depth: Math.max(-1, Math.min(1, Math.round(this.place.depth) + step.y)) });
    if (step.x && Math.abs(this.place.depth) < 0.2) this.move({ plane: Math.max(-1, Math.min(this.lastPlane, Math.round(this.place.plane) + step.x)), depth: 0 });
  }

  nudge(dx: number, dy: number): void {
    // Desktop drag: mouse right = across to the right, mouse up (dy < 0: the screen's y runs down) = forward.
    this.move({ plane: this.place.plane + dx * 0.01, depth: this.place.depth - dy * 0.01 });
  }

  private move(want: { plane: number; depth: number }): void {
    const r = hGate(this.place, want, this.slots);
    this.place = { plane: r.plane, depth: r.depth };
    this.draw();
    if (r.gear !== this.gear) {
      this.gear = r.gear;
      this.ctx?.haptic(r.gear ? 0.8 : 0.3, 30);
      this.ctx?.emit(this.channel, r.gear);
    }
  }

  sync(state: TruckState): void {
    if (this.held) return;
    if (this.awaiting(state.gear === this.gear)) return;
    if (state.gear !== this.gear) {
      this.gear = state.gear;
      this.place = { ...(this.slots[state.gear] ?? this.slots[0]) };
      this.draw();
    }
  }
}
