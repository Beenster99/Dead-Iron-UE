import * as THREE from 'three';
import { CONFIG } from '../config';
import type { TruckState } from '../sim/world';
import { Control } from './Control';

/**
 * A small drain tap worked by hand (run 2, P2: the one under the fuel filter's glass bowl): a
 * press turns its T-handle a quarter turn, across the pipe (shut) or along it (open). Like the
 * Toggle it sends its new state; the authoritative position comes from the truck's state.
 */
export class Tap extends Control {
  readonly kind = 'press' as const;
  private readonly handle = new THREE.Group();
  private open = false;

  constructor(
    id: string,
    channel: string,
    readonly label: string,
    private readonly read: (t: TruckState) => boolean,
  ) {
    super(id, channel);
    const body = new THREE.Mesh(new THREE.CylinderGeometry(0.009, 0.009, 0.03, 8), new THREE.MeshLambertMaterial({ color: 0xa8873a }));
    const bar = new THREE.Mesh(new THREE.BoxGeometry(0.045, 0.008, 0.01).translate(0, -0.02, 0), this.material(0xb8b4a8));
    this.handle.add(bar);
    this.root.add(body, this.handle);
    this.hitObjects.push(body, bar);
    this.grabShape(this.root, new THREE.SphereGeometry(CONFIG.controls.grab.switch, 8, 6).translate(0, -0.01, 0));
    this.show(false);
  }

  distanceTo(world: THREE.Vector3): number {
    return this.toLocal(world).distanceTo(new THREE.Vector3(0, -0.015, 0));
  }

  pressStart(): void {
    this.show(!this.open);
    this.markPending();
    this.ctx?.haptic(0.4, 25);
    this.ctx?.emit(this.channel, this.open ? 1 : 0);
  }

  private show(open: boolean): void {
    this.open = open;
    this.handle.rotation.y = open ? 0 : Math.PI / 2;
  }

  sync(state: TruckState): void {
    const open = this.read(state);
    if (this.awaiting(open === this.open)) return;
    if (open !== this.open) this.show(open);
  }
}
