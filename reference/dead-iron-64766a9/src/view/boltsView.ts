import * as THREE from 'three';

/**
 * Bolts and screws, drawn (renovation step R3; app/bolting.ts says which and where): while you
 * hold the spanner, the hex heads of the bolts on the trucks near you; while you hold the
 * screwdriver, the screws' heads. A bolt that is in is steel; one that is out of a part still on
 * (to be put back) is pale. The ring round the bolt being turned fills as it turns.
 * Two instanced meshes and a ring: three draw calls at most, and none without the tool.
 */
const MAX = 256;
const HEX = new THREE.CylinderGeometry(0.02, 0.02, 0.014, 6).rotateX(Math.PI / 2);
const SCREW = new THREE.CylinderGeometry(0.013, 0.013, 0.006, 10).rotateX(Math.PI / 2);
/** The mark round each fixing of the part you are on: seen through whatever is in front of it. */
const MARK = new THREE.RingGeometry(0.034, 0.05, 20);
/** The part you are on, and a part in its way: their colours. */
export const GLOW = { part: 0xf2d36b, inTheWay: 0x6fb6e8 } as const;

export class BoltsView {
  readonly group = new THREE.Group();
  private readonly solid: THREE.InstancedMesh;
  private readonly pale: THREE.InstancedMesh;
  private readonly solidScrew: THREE.InstancedMesh;
  private readonly paleScrew: THREE.InstancedMesh;
  private readonly ring: THREE.Mesh;
  /** The guide (owner, 15 Nov 2026: "make it easier visually to see what they need to take off"): a mark round each fixing of the part you are on, bright where one is in, pale where it is out; and the part itself, glowing through whatever is in front (and so any part in its way). */
  private readonly marksIn: THREE.InstancedMesh;
  private readonly marksOut: THREE.InstancedMesh;
  private readonly glows: THREE.Mesh[] = [];
  private nMarkIn = 0;
  private nMarkOut = 0;
  private nGlow = 0;
  private readonly m = new THREE.Matrix4();
  private readonly q = new THREE.Quaternion();
  private readonly one = new THREE.Vector3(1, 1, 1);
  private nIn = 0;
  private nOut = 0;
  private filled = -1;

  constructor() {
    this.group.name = 'bolts';
    const steel = new THREE.MeshLambertMaterial({ color: 0x8c8e88 });
    const ghost = new THREE.MeshBasicMaterial({ color: 0xe8f2d0, transparent: true, opacity: 0.55, depthWrite: false });
    this.solid = new THREE.InstancedMesh(HEX, steel, MAX);
    this.pale = new THREE.InstancedMesh(HEX, ghost, MAX);
    this.solidScrew = new THREE.InstancedMesh(SCREW, steel, MAX);
    this.paleScrew = new THREE.InstancedMesh(SCREW, ghost, MAX);
    for (const i of [this.solid, this.pale, this.solidScrew, this.paleScrew]) {
      i.count = 0;
      i.frustumCulled = false;
      i.userData.noInk = true;
      this.group.add(i);
    }
    const through = (color: number, opacity: number) => new THREE.MeshBasicMaterial({ color, transparent: true, opacity, depthTest: false, depthWrite: false, side: THREE.DoubleSide, forceSinglePass: true });
    this.marksIn = new THREE.InstancedMesh(MARK, through(GLOW.part, 0.95), 16);
    this.marksOut = new THREE.InstancedMesh(MARK, through(0xe8f2d0, 0.6), 16);
    for (const i of [this.marksIn, this.marksOut]) {
      i.count = 0;
      i.frustumCulled = false;
      i.renderOrder = 4;
      i.userData.noInk = true;
      this.group.add(i);
    }
    for (let k = 0; k < 3; k++) {
      const g = new THREE.Mesh(new THREE.BufferGeometry(), through(GLOW.part, 0.26));
      g.visible = false;
      g.renderOrder = 3;
      g.userData.noInk = true;
      this.glows.push(g);
      this.group.add(g);
    }
    this.ring = new THREE.Mesh(new THREE.BufferGeometry(), new THREE.MeshBasicMaterial({ color: 0xf2d36b, side: THREE.DoubleSide, forceSinglePass: true, depthTest: false, transparent: true }));
    this.ring.renderOrder = 4;
    this.ring.visible = false;
    this.ring.userData.noInk = true;
    this.group.add(this.ring);
  }

  /** Starts a frame's bolts: what kind of head this time. */
  begin(screws: boolean): void {
    this.nIn = this.nOut = 0;
    this.nMarkIn = this.nMarkOut = this.nGlow = 0;
    this.screws = screws;
  }

  /** A mark round a fixing of the part you are on (world), turned to face the eye. */
  mark(at: THREE.Vector3, eye: THREE.Vector3, isIn: boolean): void {
    const mesh = isIn ? this.marksIn : this.marksOut;
    const n = isIn ? this.nMarkIn : this.nMarkOut;
    if (n >= 16) return;
    this.m.lookAt(eye, at, new THREE.Vector3(0, 1, 0));
    this.q.setFromRotationMatrix(this.m);
    mesh.setMatrixAt(n, this.m.compose(at, this.q, this.one));
    if (isIn) this.nMarkIn++;
    else this.nMarkOut++;
  }

  /** A part made to glow through whatever is in front of it: its shape (grip at the origin), where its grip is and its turn (world), in a colour (`GLOW`). */
  glow(shape: THREE.BufferGeometry, at: THREE.Vector3, quat: THREE.Quaternion, color: number): void {
    const g = this.glows[this.nGlow++];
    if (!g) return;
    g.geometry = shape;
    g.position.copy(at);
    g.quaternion.copy(quat);
    (g.material as THREE.MeshBasicMaterial).color.set(color);
  }
  private screws = false;

  /**
   * One bolt: where (world), the way out of the part it holds (world, unit), and whether it is in.
   * The one being turned is drawn turned `spin` rad about its axis and standing `lift` m out of its hole.
   */
  add(at: THREE.Vector3, out: THREE.Vector3, isIn: boolean, spin = 0, lift = 0): void {
    const mesh = this.screws ? (isIn ? this.solidScrew : this.paleScrew) : isIn ? this.solid : this.pale;
    const n = isIn ? this.nIn : this.nOut;
    if (n >= MAX) return;
    this.q.setFromUnitVectors(new THREE.Vector3(0, 0, 1), out);
    if (spin) this.q.multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 0, 1), spin));
    const p = lift ? at.clone().addScaledVector(out, lift) : at;
    mesh.setMatrixAt(n, this.m.compose(p, this.q, this.one));
    if (isIn) this.nIn++;
    else this.nOut++;
  }

  /** Bolts and screws just come free, falling away (drawn only, for `fall` s). */
  private readonly falling: { at: THREE.Vector3; v: THREE.Vector3; spin: THREE.Vector3; q: THREE.Quaternion; t: number; screw: boolean; fall: number }[] = [];
  private last = 0;
  /** A bolt (screw) out: it springs off its hole along `out` and drops, tumbling. */
  drop(at: THREE.Vector3, out: THREE.Vector3, screw: boolean, fall: number): void {
    if (this.falling.length >= 4) this.falling.shift();
    const q = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 0, 1), out);
    this.falling.push({ at: at.clone().addScaledVector(out, 0.02), v: out.clone().multiplyScalar(0.5).add(new THREE.Vector3(0, 0.6, 0)), spin: new THREE.Vector3(Math.random() * 14 - 7, Math.random() * 14 - 7, 9), q, t: 0, screw, fall });
  }

  /** Ends the frame: shows what was added (nothing: all hidden). `turning`: the bolt being turned (where, facing the eye) and how far through, 0..1. */
  end(turning: { at: THREE.Vector3; eye: THREE.Vector3; done: number } | null): void {
    const [a, b, c, d] = [this.solid, this.pale, this.solidScrew, this.paleScrew];
    a.count = this.screws ? 0 : this.nIn;
    b.count = this.screws ? 0 : this.nOut;
    c.count = this.screws ? this.nIn : 0;
    d.count = this.screws ? this.nOut : 0;
    // The ones falling free: after the rest, in the solid heads of their kind.
    const now = performance.now() / 1000;
    const dt = Math.min(0.05, Math.max(0, now - this.last));
    this.last = now;
    for (const f of this.falling) {
      f.t += dt;
      f.v.y -= 9.81 * dt;
      f.at.addScaledVector(f.v, dt);
      f.q.multiply(new THREE.Quaternion().setFromEuler(new THREE.Euler(f.spin.x * dt, f.spin.y * dt, f.spin.z * dt)));
      const mesh = f.screw ? c : a;
      if (mesh.count < MAX) mesh.setMatrixAt(mesh.count++, this.m.compose(f.at, f.q, this.one));
    }
    for (let i = this.falling.length - 1; i >= 0; i--) if (this.falling[i].t > this.falling[i].fall) this.falling.splice(i, 1);
    this.marksIn.count = this.nMarkIn;
    this.marksOut.count = this.nMarkOut;
    this.glows.forEach((g, k) => (g.visible = k < this.nGlow));
    for (const i of [a, b, c, d, this.marksIn, this.marksOut]) i.instanceMatrix.needsUpdate = true;
    this.ring.visible = !!turning;
    if (!turning) return;
    const step = Math.round(turning.done * 24);
    if (step !== this.filled) {
      this.filled = step;
      this.ring.geometry.dispose();
      this.ring.geometry = new THREE.RingGeometry(0.03, 0.042, 24, 1, Math.PI / 2, -Math.max(0.01, (step / 24) * Math.PI * 2));
    }
    this.ring.position.copy(turning.at);
    this.ring.lookAt(turning.eye);
  }

  /** Nothing to show (no tool for them in hand). */
  hide(): void {
    this.nIn = this.nOut = this.nMarkIn = this.nMarkOut = this.nGlow = 0;
    this.falling.length = 0;
    this.end(null);
  }
}
