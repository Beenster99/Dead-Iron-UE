import * as THREE from 'three';
import type { TruckState } from '../sim/world';
import { Control } from './Control';

/**
 * A filler cap (fuel tank, radiator, oil): a press on it takes it off or puts it back. Off,
 * it sits lifted and to one side of its neck (`aside`, in the cap's own frame), so you can see
 * and pour into the neck. `root` is at the cap's seat.
 */
export class Cap extends Control {
  readonly kind = 'press' as const;
  private readonly lid = new THREE.Group();
  private open = false;
  private shift = 0;
  private last = 0;

  constructor(
    id: string,
    channel: string,
    readonly label: string,
    private readonly mesh: THREE.Mesh,
    private readonly aside: THREE.Vector3,
    private readonly read: (t: TruckState) => boolean,
  ) {
    super(id, channel);
    this.lid.add(mesh);
    this.root.add(this.lid);
    this.hitObjects.push(mesh);
  }

  distanceTo(world: THREE.Vector3): number {
    return this.lid.getWorldPosition(new THREE.Vector3()).distanceTo(world);
  }

  pressStart(): void {
    this.open = !this.open;
    this.markPending();
    this.ctx?.haptic(0.5, 40);
    this.ctx?.emit(this.channel, this.open ? 1 : 0);
  }

  setHover(on: boolean): void {
    if (on === this.hovered) return;
    this.hovered = on;
    (this.mesh.material as THREE.MeshLambertMaterial).emissive.setHex(on ? 0x2a3a2a : 0x000000);
  }

  sync(state: TruckState): void {
    const want = this.read(state);
    if (!this.awaiting(want === this.open)) this.open = want;
    const now = performance.now() / 1000;
    const dt = Math.min(0.1, this.last ? now - this.last : 0);
    this.last = now;
    this.shift += Math.max(-dt * 4, Math.min(dt * 4, (this.open ? 1 : 0) - this.shift));
    // Up off the neck first, then across.
    const up = Math.min(1, this.shift * 2);
    const across = Math.max(0, this.shift * 2 - 1);
    this.lid.position.set(this.aside.x * across, this.aside.y * up, this.aside.z * across);
    this.lid.rotation.z = across * 0.5;
  }
}
