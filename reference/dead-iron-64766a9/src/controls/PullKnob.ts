import * as THREE from 'three';
import { CONFIG } from '../config';
import type { TruckState } from '../sim/world';
import { Control } from './Control';

/**
 * A pull knob on a cable (the engine stop): a press pulls it out, another pushes it back in.
 * It slides along its local Y axis. (Build step 6 makes it a real pull with the hand, and
 * lets it seize.)
 */
export class PullKnob extends Control {
  readonly kind = 'press' as const;
  private readonly knob = new THREE.Group();
  private out = false;

  constructor(
    id: string,
    channel: string,
    readonly label: string,
    knobColor: number,
    private readonly read: (t: TruckState) => boolean,
  ) {
    super(id, channel);
    // (Drawn at CONFIG.controls.pull of its old width, nearer a real one; found by a larger unseen shape.)
    const S = CONFIG.controls.pull;
    const bezel = new THREE.Mesh(new THREE.CylinderGeometry(0.022 * S, 0.024 * S, 0.008, 12), new THREE.MeshLambertMaterial({ color: 0x23282c }));
    bezel.position.y = 0.004;
    // (Its stem and grip one mesh: change set 273.)
    const grip = this.solid([
      [new THREE.CylinderGeometry(0.006 * S, 0.006 * S, 0.07, 8).translate(0, -0.005, 0), 0x9a9ea2],
      [new THREE.CylinderGeometry(0.024 * S, 0.02 * S, 0.022 * S, 12).translate(0, 0.036, 0), knobColor],
    ]);
    this.knob.add(grip);
    this.root.add(bezel, this.knob);
    this.hitObjects.push(grip, bezel);
    this.gripMark(this.knob, new THREE.Vector3(0, 0.036, 0));
    this.grabShape(this.knob, new THREE.SphereGeometry(CONFIG.controls.grab.switch, 8, 6).translate(0, 0.034, 0));
    this.show(false);
  }

  distanceTo(world: THREE.Vector3): number {
    return this.toLocal(world).distanceTo(new THREE.Vector3(0, 0.036 + this.knob.position.y, 0));
  }

  pressStart(): void {
    this.show(!this.out);
    this.markPending();
    this.ctx?.haptic(0.6, 40);
    this.ctx?.emit(this.channel, this.out ? 1 : 0);
  }

  private show(out: boolean): void {
    this.out = out;
    this.knob.position.y = out ? 0.045 : 0;
  }

  sync(state: TruckState): void {
    const out = this.read(state);
    if (this.awaiting(out === this.out)) return;
    if (out !== this.out) this.show(out);
  }
}
