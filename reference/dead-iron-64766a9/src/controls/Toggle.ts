import * as THREE from 'three';
import { CONFIG } from '../config';
import type { TruckState } from '../sim/world';
import { Control } from './Control';

/**
 * Toggle switch (the headlights), from Workboat World's: a press flips it; the bat tilts
 * forward (on) or back (off). The authoritative position comes from the truck's state.
 */
export class Toggle extends Control {
  readonly kind = 'press' as const;
  private readonly bat = new THREE.Group();
  private on = false;

  constructor(
    id: string,
    channel: string,
    readonly label: string,
    private readonly read: (t: TruckState) => boolean,
  ) {
    super(id, channel);
    // (Drawn at CONFIG.controls.toggle of its old size, nearer a real one; found by a larger unseen shape.)
    const S = CONFIG.controls.toggle;
    const plate = new THREE.Mesh(new THREE.BoxGeometry(0.05 * S, 0.012 * S, 0.065 * S), new THREE.MeshLambertMaterial({ color: 0x23282c }));
    plate.position.y = 0.006 * S;
    // (The bat and its tip one mesh: change set 273.)
    const bat = this.solid([
      [new THREE.CylinderGeometry(0.006 * S, 0.008 * S, 0.04 * S, 8).translate(0, 0.02 * S, 0), 0xd8dadc],
      [new THREE.SphereGeometry(0.01 * S, 8, 6).translate(0, 0.04 * S, 0), 0xd8dadc],
    ]);
    this.bat.position.y = 0.012 * S;
    this.bat.add(bat);
    this.root.add(plate, this.bat);
    this.hitObjects.push(bat, plate);
    this.grabShape(this.root, new THREE.SphereGeometry(CONFIG.controls.grab.switch, 8, 6).translate(0, 0.022 * S, 0));
    this.show(false);
  }

  distanceTo(world: THREE.Vector3): number {
    return this.toLocal(world).distanceTo(new THREE.Vector3(0, 0.03, 0));
  }

  pressStart(): void {
    this.show(!this.on);
    this.markPending();
    this.ctx?.haptic(0.5, 30);
    this.ctx?.emit(this.channel, this.on ? 1 : 0);
  }

  private show(on: boolean): void {
    this.on = on;
    this.bat.rotation.x = on ? -0.45 : 0.45;
  }

  sync(state: TruckState): void {
    const on = this.read(state);
    if (this.awaiting(on === this.on)) return;
    if (on !== this.on) this.show(on);
  }
}
