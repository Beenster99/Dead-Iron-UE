import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * WHERE TO HIT, drawn (change set 299; sim/restore.ts `dentMarks` says where): with the hammer in
 * hand, a small dot on the metal as it was made over every bit of her still pressed in, warm and
 * large where it is deep, cool and small where little is left, gone once it is beaten out. Each
 * dot faces you and is drawn `pull` m toward your eye from the metal, so it shows over the hollow
 * and over a panel's edge, while anything truly in front of it (her far side from the near, a door
 * pillar) still hides it. One instanced mesh: one draw call, and only while shown.
 */
const M = CONFIG.restore.hammer.marks;
const DOT = new THREE.CircleGeometry(0.5, 10);
const DEEP = new THREE.Color(M.deep);
const SHALLOW = new THREE.Color(M.shallow);

export class DentMarksView {
  readonly mesh: THREE.InstancedMesh;
  private n = 0;
  private readonly m = new THREE.Matrix4();
  private readonly q = new THREE.Quaternion();
  private readonly s = new THREE.Vector3();
  private readonly p = new THREE.Vector3();
  private readonly c = new THREE.Color();
  private readonly e = new THREE.Vector3();
  private readonly up = new THREE.Vector3(0, 1, 0);

  constructor() {
    const mat = new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: M.opacity, depthTest: true, depthWrite: false, side: THREE.DoubleSide, forceSinglePass: true });
    this.mesh = new THREE.InstancedMesh(DOT, mat, M.most);
    this.mesh.name = 'dentMarks';
    this.mesh.instanceColor = new THREE.InstancedBufferAttribute(new Float32Array(M.most * 3), 3);
    this.mesh.count = 0;
    this.mesh.frustumCulled = false;
    this.mesh.renderOrder = 5;
    this.mesh.visible = false;
    this.mesh.userData.noInk = true;
    this.mesh.userData.noShadow = true;
    // (Never hit by a pick's ray: they are drawn over the truck, not on her.)
    this.mesh.raycast = () => {};
  }

  /** Starts a new set of dots. */
  begin(): void {
    this.n = 0;
  }

  /** A dot at `at` (world), turned to `eye`, `left` (0..1) still to come out, `size` m across at its deepest. */
  dot(at: THREE.Vector3, left: number, size: number, eye: THREE.Vector3): void {
    if (this.n >= M.most) return;
    const d = this.e.copy(eye).sub(at).length();
    this.p.copy(at).lerp(eye, Math.min(0.5, M.pull / Math.max(d, 1e-3)));
    this.m.lookAt(eye, this.p, this.up);
    this.q.setFromRotationMatrix(this.m);
    const k = size * (0.55 + 0.45 * left);
    this.mesh.setMatrixAt(this.n, this.m.compose(this.p, this.q, this.s.set(k, k, k)));
    this.mesh.setColorAt(this.n, this.c.copy(SHALLOW).lerp(DEEP, left));
    this.n++;
  }

  /** Shows the dots added since `begin`. */
  end(): void {
    this.mesh.count = this.n;
    this.mesh.visible = this.n > 0;
    this.mesh.instanceMatrix.needsUpdate = true;
    if (this.mesh.instanceColor) this.mesh.instanceColor.needsUpdate = true;
  }

  hide(): void {
    this.n = 0;
    this.end();
  }
}
