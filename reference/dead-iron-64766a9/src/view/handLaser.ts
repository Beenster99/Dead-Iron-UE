/**
 * THE HANDS' LASERS in VR (owner, 23 Nov 2026: "I need a laser pointer from the hand in VR to see
 * what I'm pointing at. That'll make it easier to click things"). A thin beam from each free hand
 * along its pointing ray, shown only while that ray is on something clicked from a distance (the
 * menu card, the barn's board, a plan board's sheet), with a small dot where it lands (App.updateLaser). Drawing only: what the hand picks is still each picker's own rule (the switches' blue beam,
 * the menu, the board). Two beams and two dots: four small draw calls, VR only.
 */
import * as THREE from 'three';
import { CONFIG } from '../config';

const UP = new THREE.Vector3(0, 1, 0);

export type Hand = 'left' | 'right';

export class HandLaser {
  readonly group = new THREE.Group();
  private readonly parts: Record<Hand, { line: THREE.Mesh; dot: THREE.Mesh }>;

  constructor() {
    const L = CONFIG.xr.laser;
    const make = (): { line: THREE.Mesh; dot: THREE.Mesh } => {
      // (A thin open tube a metre long up +y from its foot, stretched to the length each frame: a
      // GL line is one pixel wide whatever the distance, too faint in the headset. Bright at the
      // hand, fainter at its end: colours at its two rings, added over what is behind.)
      const g = new THREE.CylinderGeometry(L.width, L.width, 1, 6, 1, true).translate(0, 0.5, 0);
      const c = new THREE.Color(L.colour);
      const pos = g.attributes.position;
      const col = new Float32Array(pos.count * 3);
      for (let i = 0; i < pos.count; i++) {
        const k = pos.getY(i) > 0.5 ? L.tail : 1;
        col.set([c.r * k, c.g * k, c.b * k], i * 3);
      }
      g.setAttribute('color', new THREE.BufferAttribute(col, 3));
      const line = new THREE.Mesh(g, new THREE.MeshBasicMaterial({ vertexColors: true, transparent: true, opacity: L.opacity, blending: THREE.AdditiveBlending, depthWrite: false, fog: false, toneMapped: false }));
      line.frustumCulled = false;
      line.userData.noShadow = true;
      line.name = 'handLaser';
      const dot = new THREE.Mesh(new THREE.SphereGeometry(L.dot, 8, 6), new THREE.MeshBasicMaterial({ color: L.colour, fog: false, toneMapped: false }));
      dot.userData.noShadow = true;
      this.group.add(line, dot);
      line.visible = dot.visible = false;
      return { line, dot };
    };
    this.parts = { left: make(), right: make() };
  }

  /** Show `hand`'s laser from `from` along `dir` (a unit vector) for `length` m; `hit`: it lands on something there (the dot). */
  set(hand: Hand, from: THREE.Vector3, dir: THREE.Vector3, length: number, hit: boolean): void {
    const p = this.parts[hand];
    p.line.position.copy(from);
    p.line.quaternion.setFromUnitVectors(UP, dir);
    p.line.scale.set(1, Math.max(1e-3, length), 1);
    p.line.visible = true;
    p.dot.visible = hit;
    if (hit) p.dot.position.set(from.x + dir.x * length, from.y + dir.y * length, from.z + dir.z * length);
  }

  hide(hand: Hand): void {
    this.parts[hand].line.visible = false;
    this.parts[hand].dot.visible = false;
  }
}
