import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * THE RIGGING GUIDE (owner, 17 Nov 2026: "improve the guidance for how to use the block and
 * tackle"). While you rig the tree strap and its snatch block, the next step is shown in the
 * world: a ring round the thing to go to next (a tree for the strap, the block for the cable,
 * her own tow hook for the double line), pulsing and seen through anything, and a line of
 * dots that flow from where you are (the hook in your hand) to it. In VR and on desktop alike;
 * app/App.ts `rigging` says what the next step is. Two draw calls, none when nothing is shown.
 */
const MAX_DOTS = 90;

export class RiggingGuide {
  readonly group = new THREE.Group();
  private readonly dots: THREE.InstancedMesh;
  private readonly ring: THREE.Mesh;
  private readonly m = new THREE.Matrix4();
  private readonly q = new THREE.Quaternion();
  private readonly one = new THREE.Vector3(1, 1, 1);

  constructor() {
    const G = CONFIG.kit.guide;
    const through = (opacity: number): THREE.MeshBasicMaterial => new THREE.MeshBasicMaterial({ color: G.colour, transparent: true, opacity, depthTest: false, depthWrite: false });
    this.dots = new THREE.InstancedMesh(new THREE.SphereGeometry(G.dot, 6, 4), through(0.85), MAX_DOTS);
    this.ring = new THREE.Mesh(new THREE.TorusGeometry(G.ring, G.ring * 0.12, 6, 28), through(0.9));
    for (const o of [this.dots, this.ring]) {
      o.frustumCulled = false;
      o.renderOrder = 5;
      o.userData.noInk = true;
      o.visible = false;
      this.group.add(o);
    }
    this.group.name = 'riggingGuide';
  }

  /**
   * This frame's guide: the ring round `to` (world; null: none), turned to face `eye`, and the
   * dots from `from` to it (null: no dots), flowing toward it by the clock `now` (s).
   */
  show(from: THREE.Vector3 | null, to: THREE.Vector3 | null, eye: THREE.Vector3, now: number): void {
    const G = CONFIG.kit.guide;
    this.ring.visible = !!to;
    this.dots.visible = !!(from && to);
    if (!to) return;
    this.ring.position.copy(to);
    this.ring.lookAt(eye);
    this.ring.scale.setScalar(1 + 0.18 * Math.sin(now * 5));
    if (!from) return;
    const d = to.clone().sub(from);
    const len = d.length();
    const n = Math.min(MAX_DOTS, Math.floor(len / G.spacing));
    // (The dots sag a little between the ends, as the cable will, and move along toward the ring.)
    const flow = (now * G.flow) % G.spacing;
    let k = 0;
    const p = new THREE.Vector3();
    for (let i = 0; i < n; i++) {
      const s = (i * G.spacing + flow) / len;
      if (s >= 1) break;
      p.copy(from).addScaledVector(d, s);
      p.y -= Math.min(0.6, 0.05 * len) * 4 * s * (1 - s);
      this.dots.setMatrixAt(k++, this.m.compose(p, this.q, this.one));
    }
    this.dots.count = k;
    this.dots.instanceMatrix.needsUpdate = true;
  }

  hide(): void {
    this.ring.visible = this.dots.visible = false;
  }
}
