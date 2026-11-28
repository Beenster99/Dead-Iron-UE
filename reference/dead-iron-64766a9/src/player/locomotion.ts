import * as THREE from 'three';
import { CONFIG } from '../config';
import { groundHeight, inField, inPit, keepInPit } from '../sim/terrain';
import { len2 } from '../core/math';

/**
 * Where the player stands: feet position on the ground and the rig's yaw. Walking comes in
 * as a displacement in world axes (from the desktop keys or the VR stick); the feet follow
 * the ground height smoothly, and solid things (posts, trees, the truck) push you out of them.
 */
export interface Obstacle {
  x: number;
  z: number;
  r: number;
}

export class Locomotion {
  readonly position = new THREE.Vector3();
  yaw = 0;
  /**
   * How far above (+) or below (-) the ground you have pulled yourself (grab-the-world, VR):
   * kept as you walk, until you're put somewhere new (`settle`).
   */
  lift = 0;
  /** A jump (CONFIG.locomotion.jump): how high you are off your feet now (m), and how fast you rise (m/s). */
  hop = 0;
  private hopSpeed = 0;
  /** The stick's crouch (VR, CONFIG.locomotion.crouch): how far down you are (m). */
  duck = 0;
  private groundY = 0;

  /** Where your feet are on the ground (m), as eased (without a jump, a crouch or a pull). */
  get feet(): number {
    return this.groundY;
  }

  constructor(x: number, z: number, yaw: number) {
    this.position.set(x, groundHeight(x, z), z);
    this.groundY = this.position.y;
    this.yaw = yaw;
  }

  /** Move the feet by (dx, dz) in the world, staying out of the obstacles. */
  walk(dx: number, dz: number, obstacles: Obstacle[], dt: number): void {
    // Not off the field's edge: a step that would go there is tried along each axis alone.
    const ok = (x: number, z: number) => inField(x, z, 1);
    const { x, z } = this.position;
    // (Down in the barn's pit, change set 284: its walls keep you in it, but for its steps.)
    const pit = inPit(x, z, this.groundY);
    if (!ok(x + dx, z + dz)) {
      if (ok(x + dx, z)) dz = 0;
      else if (ok(x, z + dz)) dx = 0;
      else dx = dz = 0;
    }
    this.position.x += dx;
    this.position.z += dz;
    for (const o of obstacles) {
      const ox = this.position.x - o.x;
      const oz = this.position.z - o.z;
      const d = len2(ox, oz);
      const min = o.r + 0.35;
      if (d < min && d > 1e-4) {
        this.position.x = o.x + (ox / d) * min;
        this.position.z = o.z + (oz / d) * min;
      }
    }
    if (pit) keepInPit(this.position);
    const g = groundHeight(this.position.x, this.position.z);
    const k = Math.min(1, dt * CONFIG.locomotion.groundFollow);
    this.groundY += (g - this.groundY) * k;
    // Don't lag into the ground on a steep step.
    if (this.groundY < g - 0.3) this.groundY = g - 0.3;
    // A jump: up and down under gravity. (A long frame, or a teleport's walk of a second, takes a twentieth.)
    if (this.hop > 0 || this.hopSpeed > 0) {
      const h = Math.min(dt, 0.05);
      this.hopSpeed -= CONFIG.locomotion.jump.gravity * h;
      this.hop += this.hopSpeed * h;
      if (this.hop <= 0) this.hop = this.hopSpeed = 0;
    }
    this.position.y = this.groundY + this.lift + this.hop - this.duck;
  }

  /** Jump, if your feet are on something (not already in the air). Returns whether you did. */
  jump(): boolean {
    if (this.hop > 0 || this.hopSpeed > 0) return false;
    this.hopSpeed = CONFIG.locomotion.jump.speed;
    this.hop = 1e-4;
    return true;
  }

  /** The stick's crouch (VR): eased down while `down`, back up when not. */
  crouch(down: boolean, dt: number, lie = 0): void {
    const C = CONFIG.locomotion.crouch;
    // (`lie`: lying down, this far down instead: CONFIG.locomotion.lie.)
    const want = lie > 0 ? lie : down ? C.depth : 0;
    this.duck += Math.max(-C.speed * dt, Math.min(C.speed * dt, want - this.duck));
  }

  /** A pull up or down (grab-the-world), within its limits. */
  pullUp(dy: number): void {
    const G = CONFIG.locomotion.grab;
    this.lift = Math.max(-G.lowest, Math.min(G.climb, this.lift + dy));
    this.position.y = this.groundY + this.lift + this.hop - this.duck;
  }

  /** Turn by `turn` (rad, about +Y) about the vertical through (px, pz): the rig's yaw and the feet together. */
  turnAbout(turn: number, px: number, pz: number): void {
    const c = Math.cos(turn);
    const s = Math.sin(turn);
    const x = this.position.x - px;
    const z = this.position.z - pz;
    this.position.x = px + x * c + z * s;
    this.position.z = pz - x * s + z * c;
    this.yaw += turn;
  }

  /**
   * Flown (the jet suit, docs/JET_SUIT_PLAN.md): the feet put at (x, y, z), off the ground. Walking
   * takes up again from there once you land (the ground under you is where the feet then ease to).
   */
  airAt(x: number, y: number, z: number): void {
    this.position.set(x, y, z);
    this.groundY = groundHeight(x, z);
    this.lift = this.hop = this.hopSpeed = 0;
  }

  /** Put somewhere new: back on the ground at your own height. */
  settle(): void {
    this.lift = 0;
    this.hop = this.hopSpeed = 0;
  }

  snapTurn(sign: number): void {
    this.yaw += (sign * CONFIG.locomotion.snapTurnDeg * Math.PI) / 180;
  }
}
