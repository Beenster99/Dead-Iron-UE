import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { CONFIG } from '../config';
import { groundHeight } from '../sim/terrain';
import type { WorldState } from '../sim/world';
import { REGION } from '../world/region';
import { len2 } from '../core/math';

/**
 * FIELD GATES across the old roads (W5; `Region.fieldGates`, `WorldState.gates`, intent `fieldGate`): a timber
 * five-bar gate between two posts, hung on the left post, swinging open through a right angle
 * when someone opens it (and back when shut). Each gate's posts are one mesh with the
 * estate's others; its leaf is its own (it moves).
 */
export class FieldGateView {
  readonly group = new THREE.Group();
  private readonly leaves = new Map<string, { leaf: THREE.Object3D; swing: number }>();

  constructor() {
    const wood = new THREE.MeshLambertMaterial({ color: 0x8a7a5c });
    const posts: THREE.BufferGeometry[] = [];
    for (const g of REGION.fieldGates ?? []) {
      const cx = Math.cos(g.yaw);
      const cz = -Math.sin(g.yaw);
      const half = g.width / 2;
      const y = groundHeight(g.x, g.z);
      for (const s of [-1, 1]) posts.push(new THREE.BoxGeometry(0.18, 1.7, 0.18).translate(g.x + cx * s * (half + 0.12), y + 0.6, g.z + cz * s * (half + 0.12)));
      // The leaf, made about its hinge (at its own origin), along its local +x.
      const bars: THREE.BufferGeometry[] = [];
      for (let k = 0; k < 5; k++) bars.push(new THREE.BoxGeometry(g.width, 0.07, 0.05).translate(g.width / 2, 0.15 + k * 0.24, 0));
      for (const at of [0.04, g.width - 0.04]) bars.push(new THREE.BoxGeometry(0.09, 1.15, 0.07).translate(at, 0.6, 0));
      const brace = new THREE.BoxGeometry(len2(g.width, 1.0), 0.07, 0.05);
      brace.rotateZ(Math.atan2(1.0, g.width));
      brace.translate(g.width / 2, 0.62, 0);
      bars.push(brace);
      const leaf = new THREE.Mesh(mergeGeometries(bars.map((b) => b.toNonIndexed())), wood);
      // (Hung on the left post as you face along the old road.)
      const hinge = new THREE.Object3D();
      hinge.position.set(g.x - cx * half, y, g.z - cz * half);
      hinge.rotation.y = g.yaw;
      hinge.add(leaf);
      hinge.name = `gate:${g.id}`;
      this.group.add(hinge);
      this.leaves.set(g.id, { leaf: hinge, swing: 0 });
    }
    if (posts.length) this.group.add(new THREE.Mesh(mergeGeometries(posts.map((p) => p.toNonIndexed())), wood));
    this.group.name = 'fieldGates';
  }

  /** Each frame: each gate swings toward open or shut. */
  update(s: WorldState, dt: number, eye?: THREE.Vector3): void {
    for (const g of REGION.fieldGates ?? []) {
      const l = this.leaves.get(g.id)!;
      // (Not drawn far off: W6, `scenery.smallRange`.)
      this.group.visible = !eye || len2(g.x - eye.x, g.z - eye.z) < CONFIG.scenery.smallRange;
      const want = s.gates?.[g.id] ? 1 : 0;
      l.swing += Math.max(-dt * 0.8, Math.min(dt * 0.8, want - l.swing));
      l.leaf.rotation.y = g.yaw + l.swing * (Math.PI / 2);
    }
  }

  /** Where each gate's latch is (its free end, as it now hangs), for the hands. */
  latch(id: string): THREE.Vector3 | null {
    const l = this.leaves.get(id);
    if (!l) return null;
    const g = (REGION.fieldGates ?? []).find((q) => q.id === id)!;
    return l.leaf.localToWorld(new THREE.Vector3(g.width - 0.1, 0.9, 0));
  }
}
