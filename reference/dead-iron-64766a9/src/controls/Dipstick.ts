import * as THREE from 'three';
import type { TruckState } from '../sim/world';
import { Control, type Pointer } from './Control';

/**
 * The oil dipstick: grip its ring and draw it up out of its tube (it follows the hand along
 * its own line, up to `pull` m); let go and it drops back. The wet length at its foot is the
 * oil in the sump, against the two notches for LOW and FULL: that is the only reading.
 * `root` is at the top of the tube, its y axis along the stick.
 */
const FRESH = new THREE.Color(0x9a6a1c);
const OLD = new THREE.Color(0x120d07);

export class Dipstick extends Control {
  readonly kind = 'grab' as const;
  readonly label = 'Oil dipstick: draw it out to read it';
  private readonly stick = new THREE.Group();
  private readonly oil: THREE.Mesh;
  private out = 0;
  private level = 0;

  constructor(
    id: string,
    length: number,
    private readonly pull: number,
    private readonly read: (t: TruckState) => number,
  ) {
    super(id, id);
    const hit = new THREE.Mesh(new THREE.BoxGeometry(0.08, 0.09, 0.08).translate(0, 0.02, 0), new THREE.MeshBasicMaterial({ visible: false }));
    // The notches: LOW at 3 cm from the foot, FULL at 9 cm. (The oil's film stands 1.75 mm proud of
    // the blade and the notches as much again of it: any closer, their faces flickered together.)
    // (Blade, ring and notches one mesh: change set 273. The oil's film is its own: it changes.)
    const stick = this.solid([
      [new THREE.BoxGeometry(0.012, length, 0.003).translate(0, -length / 2, 0), 0xa0a4a6],
      [new THREE.TorusGeometry(0.024, 0.007, 5, 10).rotateY(Math.PI / 2).translate(0, 0.024, 0), 0xd8962a],
      ...[0.03, 0.09].map((y) => [new THREE.BoxGeometry(0.019, 0.003, 0.01).translate(0, -length + y, 0), 0x2a2c2e] as const),
    ]);
    this.oil = new THREE.Mesh(new THREE.BoxGeometry(0.0155, 1, 0.0065).translate(0, 0.5, 0), new THREE.MeshLambertMaterial({ color: 0x1a140c }));
    this.oil.position.y = -length;
    this.stick.add(stick, hit, this.oil);
    this.root.add(this.stick);
    this.hitObjects.push(hit);
  }

  distanceTo(world: THREE.Vector3): number {
    return this.stick.worldToLocal(world.clone()).distanceTo(new THREE.Vector3(0, 0.024, 0));
  }

  grabStart(p: Pointer): void {
    this.held = true;
    this.grabMove(p);
  }

  grabMove(p: Pointer): void {
    this.out = Math.min(this.pull, Math.max(0, this.toLocal(p.position).y - 0.024));
    this.stick.position.y = this.out;
  }

  grabEnd(): void {
    this.held = false;
  }

  /** Desktop: with a hand on it, it is drawn out and held up to look at. */
  keyWork(): void {
    this.out += (this.pull - this.out) * 0.15;
    this.stick.position.y = this.out;
  }

  get keyHint(): string {
    return 'drawn out; click again to put it back';
  }

  sync(state: TruckState): void {
    // The oil only wets it while it is home in the sump.
    if (this.out < 0.01) {
      this.level = this.read(state);
      // Its colour too (change set 233, the oil change): fresh oil amber, old oil black.
      const age = Math.min(1, state.systems.oilAge ?? 0);
      (this.oil.material as THREE.MeshLambertMaterial).color.copy(FRESH).lerp(OLD, Math.sqrt(age));
    }
    // Full (1.0) wets it to the FULL notch, 9 cm up.
    this.oil.scale.y = Math.max(0.002, this.level * 0.09);
    if (this.held) return;
    this.out *= 0.7;
    this.stick.position.y = this.out;
  }
}
