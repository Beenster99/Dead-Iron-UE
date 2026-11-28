import * as THREE from 'three';
import type { TruckState } from '../sim/world';
import { Control } from './Control';

/**
 * A panel on a hinge that is lifted open and dropped shut (the bonnet's side panels, the
 * cab's doors): a
 * press on it (the hand on its handle and the trigger or grip; a click on desktop) swings
 * it the other way. `root` sits on the hinge line with its x axis along it; the panel
 * turns about that axis inside it.
 */
export class HingedPanel extends Control {
  readonly kind = 'press' as const;
  private readonly leaf = new THREE.Group();
  private open = false;
  private angle = 0;
  private last = 0;

  constructor(
    id: string,
    channel: string,
    readonly label: string,
    private readonly mesh: THREE.Mesh,
    /** Where a hand takes hold of it, in the hinge's own frame (shut). */
    private readonly handle: THREE.Vector3,
    /** How far it swings open (rad about the hinge; its sign is the way it opens). */
    private readonly openAngle: number,
    private readonly read: (t: TruckState) => boolean,
    /** Other places a hand can take hold of it (a door's handle on its other face). */
    private readonly otherHandles: THREE.Vector3[] = [],
  ) {
    super(id, channel);
    this.leaf.add(mesh);
    this.root.add(this.leaf);
    this.hitObjects.push(mesh);
  }

  distanceTo(world: THREE.Vector3): number {
    const p = this.leaf.worldToLocal(world.clone());
    return Math.min(p.distanceTo(this.handle), ...this.otherHandles.map((h) => p.distanceTo(h)));
  }

  /**
   * A second hinge (a two-hinged bonnet's centre hinge: view/truckView.ts): clicked while open, it
   * sends `channel` 1 (its half folds up); clicked while folded, it sends 0 and shuts. Null: none.
   */
  fold: { channel: string; read: (t: TruckState) => boolean } | null = null;
  private folded = false;
  private foldAsked = 0;

  pressStart(): void {
    if (this.fold) {
      this.foldAsked = performance.now() / 1000;
      this.ctx?.haptic(0.5, 40);
      if (this.folded) {
        this.folded = false;
        this.ctx?.emit(this.fold.channel, 0);
      } else if (this.open) {
        this.folded = true;
        this.ctx?.emit(this.fold.channel, 1);
        return;
      }
    }
    this.open = !this.open;
    this.markPending();
    this.ctx?.haptic(0.5, 40);
    this.ctx?.emit(this.channel, this.open ? 1 : 0);
  }

  setHover(on: boolean): void {
    if (on === this.hovered) return;
    this.hovered = on;
    (this.mesh.material as THREE.MeshLambertMaterial).emissive.setHex(on ? 0x1c2a1c : 0x000000);
  }

  /** How fast it is swinging now (its whole travel a second). */
  swing = 0;

  sync(state: TruckState): void {
    // (What the world says of the second hinge, once a click has had time to reach it.)
    if (this.fold && performance.now() / 1000 - this.foldAsked > 0.4) this.folded = this.fold.read(state);
    const want = this.read(state);
    if (!this.awaiting(want === this.open)) this.open = want;
    // It swings over about half a second (a heavy sheet on a stiff hinge).
    const now = performance.now() / 1000;
    const dt = Math.min(0.1, this.last ? now - this.last : 0);
    this.last = now;
    const target = this.open ? 1 : 0;
    const was = this.angle;
    this.angle += Math.max(-dt * 2.2, Math.min(dt * 2.2, target - this.angle));
    // (How fast it is swinging, in its eased angle: a dry hinge squeals with it, sim/hinges.ts.)
    const e0 = was * was * (3 - 2 * was);
    const e1 = this.angle * this.angle * (3 - 2 * this.angle);
    this.swing = dt > 0 ? Math.abs(e1 - e0) / dt : 0;
    const ease = this.angle * this.angle * (3 - 2 * this.angle);
    this.leaf.rotation.x = ease * this.openAngle;
  }
}
