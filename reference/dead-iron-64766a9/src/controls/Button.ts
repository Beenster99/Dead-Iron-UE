import * as THREE from 'three';
import { CONFIG } from '../config';
import type { TruckState } from '../sim/world';
import { Control } from './Control';

/**
 * Push button, from Workboat World's. 'momentary' buttons send 1 while held and 0 on release
 * (the horn); 'pulse' buttons send a single 1 on a press (START). The cap visibly goes in.
 */
export class Button extends Control {
  readonly kind = 'press' as const;
  private readonly cap: THREE.Mesh;
  private pressed = false;
  private readonly size: number;

  constructor(
    id: string,
    channel: string,
    readonly label: string,
    private readonly mode: 'momentary' | 'pulse',
    capColor: number,
    /** Lit (glowing faintly) while this is true. */
    private readonly litWhen?: (t: TruckState) => boolean,
  ) {
    super(id, channel);
    // (Drawn at CONFIG.controls.button of its old size, nearer a real one; found by a larger unseen shape.)
    const S = (this.size = CONFIG.controls.button);
    const housing = new THREE.Mesh(new THREE.CylinderGeometry(0.03 * S, 0.033 * S, 0.018 * S, 14), new THREE.MeshLambertMaterial({ color: 0x23282c }));
    housing.position.y = 0.009 * S;
    this.cap = new THREE.Mesh(new THREE.CylinderGeometry(0.022 * S, 0.022 * S, 0.016 * S, 14), this.material(capColor));
    this.cap.position.y = 0.024 * S;
    this.root.add(housing, this.cap);
    this.hitObjects.push(this.cap, housing);
    this.grabShape(this.root, new THREE.SphereGeometry(CONFIG.controls.grab.switch, 8, 6).translate(0, 0.02 * S, 0));
  }

  distanceTo(world: THREE.Vector3): number {
    return this.toLocal(world).distanceTo(this.cap.position);
  }

  pressStart(): void {
    if (this.pressed) return;
    this.pressed = true;
    this.cap.position.y = 0.017 * this.size;
    this.ctx?.haptic(0.6, 40);
    this.ctx?.emit(this.channel, 1);
  }

  pressEnd(): void {
    if (!this.pressed) return;
    this.pressed = false;
    this.cap.position.y = 0.024 * this.size;
    if (this.mode === 'momentary') this.ctx?.emit(this.channel, 0);
  }

  sync(state: TruckState): void {
    if (!this.litWhen || this.hovered) return;
    (this.cap.material as THREE.MeshLambertMaterial).emissive.setHex(this.litWhen(state) ? 0x2a4a10 : 0x000000);
  }
}
