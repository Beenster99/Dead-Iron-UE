import * as THREE from 'three';
import type { TruckState } from '../sim/world';
import { Control } from './Control';

/**
 * The tarpaulin she is found under (the spec's opening: "finds the truck under a tarpaulin").
 * Take hold of it anywhere (grip or trigger with a hand on it, or point at it; a click on
 * desktop) and it is dragged off over her tail and left in a heap behind her. It doesn't go
 * back on. `sheet` is the draped shape, in the truck's design frame; `slide` is which way and
 * how far it goes.
 */
export class Tarp extends Control {
  readonly kind = 'press' as const;
  readonly label = 'Tarpaulin: pull it off';
  /** 0 on her .. 1 off and in its heap. */
  off = 0;
  private gone = false;
  private last = 0;
  private readonly box = new THREE.Box3();

  constructor(
    readonly sheet: THREE.Mesh,
    private readonly slide: THREE.Vector3,
  ) {
    super('tarp', 'tarp');
    this.root.add(sheet);
    this.hitObjects.push(sheet);
    sheet.geometry.computeBoundingBox();
    this.box.copy(sheet.geometry.boundingBox!);
  }

  distanceTo(world: THREE.Vector3): number {
    // To the sheet's surface, near enough: how far outside (or inside) its box the hand is.
    const l = this.root.worldToLocal(world.clone());
    const outside = this.box.distanceToPoint(l);
    if (outside > 0) return outside;
    const inside = Math.min(l.x - this.box.min.x, this.box.max.x - l.x, this.box.max.y - l.y, l.z - this.box.min.z, this.box.max.z - l.z);
    return Math.max(0, inside - 0.25);
  }

  pressStart(): void {
    if (this.gone) return;
    this.gone = true;
    this.markPending();
    this.ctx?.haptic(0.7, 80);
    this.ctx?.emit(this.channel, 0);
  }

  setHover(on: boolean): void {
    if (on === this.hovered) return;
    this.hovered = on;
    (this.sheet.material as THREE.MeshLambertMaterial).emissive.setHex(on ? 0x1c2414 : 0x000000);
  }

  sync(state: TruckState): void {
    const on = state.parts.tarp;
    if (!this.awaiting(on === !this.gone)) this.gone = !on;
    const now = performance.now() / 1000;
    const dt = Math.min(0.1, this.last ? now - this.last : 0);
    this.last = now;
    this.off = Math.max(0, Math.min(1, this.off + (this.gone ? dt / 1.6 : -10)));
    this.enabled = !this.gone;
    // Dragged back over her tail, collapsing as it comes off, to a low heap on the ground.
    const u = this.off * this.off * (3 - 2 * this.off);
    this.sheet.position.copy(this.slide).multiplyScalar(u);
    const flat = Math.max(0, (u - 0.45) / 0.55);
    this.sheet.scale.set(1 - 0.25 * flat, 1 - 0.9 * flat, 1 - 0.55 * flat);
    this.sheet.position.y -= 0; // (its foot stays on the ground: the shape's own origin is there)
  }
}
