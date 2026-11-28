import * as THREE from 'three';
import { CONFIG } from '../config';
import type { KitPiece } from '../sim/world';
import { len2 } from '../core/math';

/**
 * The recovery kit, drawn (sim/kit.ts): a mesh for each plank and shovel, put where the app
 * says each frame (app/kitHands.ts knows where a piece is: on a truck, in a hand, on the
 * ground), and the pale "ghost" plank that shows where the one in your hand would lie.
 * A piece's long axis is its own z; a plank's middle and a shovel's hand-hold are its origin.
 */
const P = CONFIG.kit.plank;
const S = CONFIG.kit.shovel;
/** How many straight lengths a rope is drawn as. */
const ROPE_PARTS = 10;

function plankGeometry(broken: boolean): THREE.BufferGeometry {
  if (!broken) return new THREE.BoxGeometry(P.width, P.thick, P.length);
  // Broken: two halves, sagging to the break.
  const half = (sign: number) => new THREE.BoxGeometry(P.width, P.thick, P.length / 2 - 0.02).translate(0, 0, (sign * P.length) / 4).rotateX(sign * 0.09).translate(0, -0.05, 0);
  const a = half(1);
  const b = half(-1);
  const g = new THREE.BufferGeometry();
  for (const name of ['position', 'normal', 'uv'] as const) {
    const pa = a.getAttribute(name);
    const pb = b.getAttribute(name);
    const out = new Float32Array(pa.array.length + pb.array.length);
    out.set(pa.array as Float32Array, 0);
    out.set(pb.array as Float32Array, pa.array.length);
    g.setAttribute(name, new THREE.BufferAttribute(out, pa.itemSize));
  }
  const ia = Array.from(a.getIndex()!.array);
  const ib = Array.from(b.getIndex()!.array).map((i) => i + a.getAttribute('position').count);
  g.setIndex([...ia, ...ib]);
  return g;
}

const RP = CONFIG.kit.ramp;

/**
 * A drive-up ramp (change set 229; CONFIG.kit.ramp): pressed steel, its side outline extruded
 * across its width. Its origin is the middle of its underside; it rises toward -z (the way its
 * `yaw` points), from its toe at +z to the flat top and the stop at -z. Two side plates with the
 * deck between them, cross ribs of chequer on the slope, and feet at both ends.
 */
export function rampGeometry(): THREE.BufferGeometry {
  const L = RP.length;
  const h = L / 2;
  const plate = 0.008;
  // The outline in (along from the toe, up): the side plates are this, and the deck is its top edge.
  const shape = new THREE.Shape();
  shape.moveTo(0, 0);
  shape.lineTo(RP.slope, RP.height);
  shape.lineTo(L - RP.stopLen, RP.height);
  shape.lineTo(L - RP.stopLen, RP.height + RP.stop);
  shape.lineTo(L, RP.height + RP.stop);
  shape.lineTo(L, 0);
  shape.lineTo(L - 0.05, 0);
  shape.lineTo(L - 0.05, RP.height - 0.06);
  shape.lineTo(RP.slope + 0.02, RP.height - 0.06);
  shape.lineTo(0.12, 0.02);
  shape.lineTo(0.12, 0);
  shape.closePath();
  // (Extruded along +z by the plate's thickness, then turned so the toe is at +z and the stop at -z.)
  const side = new THREE.ExtrudeGeometry(shape, { depth: plate, bevelEnabled: false });
  side.rotateY(Math.PI / 2).translate(0, 0, h);
  const parts: THREE.BufferGeometry[] = [];
  for (const x of [-RP.width / 2, RP.width / 2 - plate]) parts.push(side.clone().translate(x, 0, 0));
  // The deck: the slope, the flat and the stop's top, as thin plates between the sides.
  const slopeLen = len2(RP.slope, RP.height);
  const deck = (from: number, to: number, y0: number, y1: number): THREE.BufferGeometry => {
    const len = len2(to - from, y1 - y0);
    const g = new THREE.BoxGeometry(RP.width - 0.004, 0.006, len);
    g.rotateX(Math.atan2(y1 - y0, to - from));
    return g.translate(0, (y0 + y1) / 2 - 0.003, h - (from + to) / 2);
  };
  parts.push(deck(0, RP.slope, 0, RP.height), deck(RP.slope, L - RP.stopLen, RP.height, RP.height), deck(L - RP.stopLen, L, RP.height + RP.stop, RP.height + RP.stop));
  // The stop's face, and ribs across the slope (the tyre's grip on it).
  parts.push(new THREE.BoxGeometry(RP.width - 0.004, RP.stop, 0.006).translate(0, RP.height + RP.stop / 2, h - (L - RP.stopLen)));
  for (let i = 1; i < 6; i++) {
    const a = (i / 6) * RP.slope;
    const y = (a / RP.slope) * RP.height;
    parts.push(new THREE.BoxGeometry(RP.width - 0.02, 0.014, 0.014).translate(0, y + 0.006, h - a));
  }
  void slopeLen;
  const merged = mergeAll(parts);
  merged.computeVertexNormals();
  return merged;
}

/** Several geometries as one (positions and normals; no index). */
function mergeAll(list: THREE.BufferGeometry[]): THREE.BufferGeometry {
  const flat = list.map((g) => (g.index ? g.toNonIndexed() : g));
  const n = flat.reduce((a, g) => a + g.getAttribute('position').count, 0);
  const pos = new Float32Array(n * 3);
  let o = 0;
  for (const g of flat) {
    pos.set(g.getAttribute('position').array as Float32Array, o);
    o += g.getAttribute('position').count * 3;
  }
  const out = new THREE.BufferGeometry();
  out.setAttribute('position', new THREE.BufferAttribute(pos, 3));
  return out;
}

export class KitView {
  readonly group = new THREE.Group();
  private readonly meshes = new Map<string, THREE.Object3D>();
  /** A piece's drawing by its id (App: what you carry is looked through, app/sight.ts). */
  meshOf(id: string): THREE.Object3D | undefined {
    return this.meshes.get(id);
  }
  private readonly brokenShown = new Set<string>();
  private readonly wood = new THREE.MeshLambertMaterial({ color: 0xb09562 });
  private readonly woodOld = new THREE.MeshLambertMaterial({ color: 0x6f6450 });
  private readonly steel = new THREE.MeshLambertMaterial({ color: 0x4c5052 });
  private readonly web = new THREE.MeshLambertMaterial({ color: 0xc27a1e });
  private readonly cord = new THREE.MeshLambertMaterial({ color: 0xb9a36a });
  private readonly earth = new THREE.MeshLambertMaterial({ color: 0x4a3c2a });
  /** The hand winch's body (painted), its wire, and the levers' grips. */
  private readonly yellow = new THREE.MeshLambertMaterial({ color: 0xb8902a });
  private readonly wireSteel = new THREE.MeshLambertMaterial({ color: 0x8a8d8f });
  private readonly grip = new THREE.MeshLambertMaterial({ color: 0x1f2022 });
  /** The lifting bag's rubberised cloth, and its hose. */
  private readonly rubber = new THREE.MeshLambertMaterial({ color: 0xc4502a });
  private readonly hoseRubber = new THREE.MeshLambertMaterial({ color: 0x1c1d1e });
  private readonly whole = plankGeometry(false);
  private readonly rampShape = rampGeometry();
  /** A drive-up ramp's paint, and a bent one's (rusty, dull). */
  private readonly rampPaint = new THREE.MeshLambertMaterial({ color: 0xb5521c, flatShading: true });
  private readonly rampBent = new THREE.MeshLambertMaterial({ color: 0x5e3a22, flatShading: true });
  private readonly snapped = plankGeometry(true);
  /** Where the plank in your hand would lie. */
  readonly ghost: THREE.Mesh;

  constructor() {
    this.group.name = 'kit';
    this.ghost = new THREE.Mesh(this.whole, new THREE.MeshBasicMaterial({ color: 0xe8e0b0, transparent: true, opacity: 0.35, depthWrite: false }));
    this.ghost.rotation.order = 'YXZ';
    this.ghost.visible = false;
    this.ghost.userData.noInk = true;
    this.group.add(this.ghost);
    // Where the piece in your hand goes back on the truck: a ring (and for a plank, a pale plank), seen through anything.
    const H = CONFIG.kit.home;
    this.homeRing = new THREE.Mesh(new THREE.TorusGeometry(H.ring, H.ring * 0.12, 6, 28), new THREE.MeshBasicMaterial({ color: H.colour, transparent: true, opacity: 0.9, depthTest: false, depthWrite: false }));
    this.homePlank = new THREE.Mesh(this.whole, new THREE.MeshBasicMaterial({ color: H.colour, transparent: true, opacity: 0.3, depthTest: false, depthWrite: false }));
    for (const o of [this.homeRing, this.homePlank]) {
      o.visible = false;
      o.frustumCulled = false;
      o.renderOrder = 5;
      o.userData.noInk = true;
      this.group.add(o);
    }
  }

  /** Where the piece in your hand goes next (app/kitHands.ts `markNext`): a small amber ring. */
  private readonly nextRing: THREE.Mesh = (() => {
    const N = CONFIG.kit.next;
    const m = new THREE.Mesh(new THREE.TorusGeometry(N.ring, N.ring * 0.16, 6, 24), new THREE.MeshBasicMaterial({ color: N.colour, transparent: true, opacity: 0.95, depthTest: false, depthWrite: false }));
    m.visible = false;
    m.frustumCulled = false;
    m.renderOrder = 5;
    m.userData.noInk = true;
    m.userData.noShadow = true;
    m.userData.noSight = true;
    return m;
  })();

  /** This frame's next step: the amber ring at `at` (world; null: none), facing `eye`, pulsing by the clock `now`. */
  showNext(at: THREE.Vector3 | null, eye: THREE.Vector3, now: number): void {
    if (this.nextRing.parent !== this.group) this.group.add(this.nextRing);
    this.nextRing.visible = !!at;
    if (!at) return;
    this.nextRing.position.copy(at);
    this.nextRing.lookAt(eye);
    this.nextRing.scale.setScalar(1 + 0.25 * Math.sin(now * 6));
  }

  /**
   * THE PLACES A CARRIED END CAN GO (K1; sim/rigAim.ts): a faint ring on each, the one the aim
   * picks bright and larger. One draw call, made on first use; nothing shown when `at` is empty.
   */
  private cands: THREE.InstancedMesh | null = null;
  showCandidates(at: THREE.Vector3[], chosen: number, eye: THREE.Vector3): void {
    const C = CONFIG.kit.aim;
    if (!this.cands) {
      this.cands = new THREE.InstancedMesh(new THREE.TorusGeometry(0.16, 0.018, 5, 18), new THREE.MeshBasicMaterial({ transparent: true, opacity: C.faint, depthWrite: false }), C.rings);
      this.cands.frustumCulled = false;
      this.cands.renderOrder = 4;
      this.cands.userData.noInk = true;
      this.cands.count = 0;
      this.group.add(this.cands);
    }
    const m = this.cands;
    m.count = Math.min(at.length, C.rings);
    const dummy = new THREE.Object3D();
    const pale = new THREE.Color(0xd9e6b0);
    const bright = new THREE.Color(0xf2d36b);
    for (let i = 0; i < m.count; i++) {
      const on = i === chosen;
      dummy.position.copy(at[i]);
      dummy.lookAt(eye);
      dummy.scale.setScalar(on ? 1.5 : 1);
      dummy.updateMatrix();
      m.setMatrixAt(i, dummy.matrix);
      m.setColorAt(i, on ? bright : pale);
    }
    m.instanceMatrix.needsUpdate = true;
    if (m.instanceColor) m.instanceColor.needsUpdate = true;
  }

  /** The ring round where the piece in your hand goes back on the truck. */
  private readonly homeRing: THREE.Mesh;
  /** A plank's place on the truck, as a pale plank. */
  private readonly homePlank: THREE.Mesh;

  /**
   * This frame's "put it back here": the ring at `at` (world; null: none) turned to face `eye`,
   * pulsing by the clock `now` until `ready` (letting go or a click would put it back), then
   * steady in the ready colour. `plank`: a plank's place and lie, shown as a pale plank.
   */
  showHome(at: THREE.Vector3 | null, ready: boolean, eye: THREE.Vector3, now: number, plank: THREE.Quaternion | null): void {
    const H = CONFIG.kit.home;
    this.homeRing.visible = !!at;
    this.homePlank.visible = !!at && !!plank;
    if (!at) return;
    const colour = ready ? H.ready : H.colour;
    (this.homeRing.material as THREE.MeshBasicMaterial).color.setHex(colour);
    (this.homePlank.material as THREE.MeshBasicMaterial).color.setHex(colour);
    this.homeRing.position.copy(at);
    this.homeRing.lookAt(eye);
    this.homeRing.scale.setScalar(ready ? 1.25 : 1 + 0.18 * Math.sin(now * 5));
    if (plank) {
      this.homePlank.position.copy(at);
      this.homePlank.quaternion.copy(plank);
    }
  }

  /** The pale ghost drawn as a plank or as a drive-up ramp. */
  ghostOf(kind: string): void {
    this.ghost.geometry = kind === 'ramp' ? this.rampShape : this.whole;
  }

  /** The mesh for a piece (made the first time it is asked for). */
  mesh(k: KitPiece): THREE.Object3D {
    let m = this.meshes.get(k.id);
    if (!m) {
      if (k.kind === 'plank') m = new THREE.Mesh(this.whole, this.wood);
      else if (k.kind === 'ramp') m = new THREE.Mesh(this.rampShape, this.rampPaint);
      else if (k.kind === 'strap') {
        // The strap and block. Carried: the webbing rolled up with the block on it. Rigged: a band round the trunk, the block on its side.
        m = new THREE.Group();
        const roll = new THREE.Group();
        roll.name = 'carried';
        roll.add(new THREE.Mesh(new THREE.CylinderGeometry(0.11, 0.11, 0.1, 10).rotateZ(Math.PI / 2), this.web), new THREE.Mesh(new THREE.CylinderGeometry(0.075, 0.075, 0.05, 10).rotateZ(Math.PI / 2).translate(0, 0, -0.18), this.steel));
        const band = new THREE.Group();
        band.name = 'rigged';
        band.add(new THREE.Mesh(new THREE.TorusGeometry(0.2, 0.03, 5, 12).rotateX(Math.PI / 2), this.web), new THREE.Mesh(new THREE.CylinderGeometry(0.085, 0.085, 0.05, 10).translate(0, -0.02, 0.27), this.steel));
        m.add(roll, band);
      } else if (k.kind === 'lash') {
        // A wheel strap (ratchet strap). Carried: a coil of webbing with the ratchet. On a wheel: a band over the tyre's top with the ratchet at the side.
        m = new THREE.Group();
        const roll = new THREE.Group();
        roll.name = 'carried';
        roll.add(new THREE.Mesh(new THREE.CylinderGeometry(0.09, 0.09, 0.07, 10).rotateZ(Math.PI / 2), this.web), new THREE.Mesh(new THREE.BoxGeometry(0.05, 0.04, 0.12).translate(0, 0, -0.12), this.steel));
        const band = new THREE.Group();
        band.name = 'rigged';
        // (Over the wheel's top and down both sides: an arch across the tyre's width, at the wheel's axis x.)
        band.add(new THREE.Mesh(new THREE.TorusGeometry(0.62, 0.02, 4, 16, Math.PI).rotateY(Math.PI / 2).translate(0, -0.6, 0), this.web), new THREE.Mesh(new THREE.BoxGeometry(0.06, 0.05, 0.08).translate(0.2, 0.0, 0), this.steel));
        m.add(roll, band);
      } else if (k.kind === 'rope') {
        // The kinetic rope: a coil when it is carried or stowed; a line of short lengths when an end is on a truck.
        m = new THREE.Group();
        const coil = new THREE.Mesh(new THREE.TorusGeometry(0.19, 0.045, 6, 14).rotateY(Math.PI / 2), this.cord);
        coil.name = 'coil';
        const line = new THREE.Group();
        line.name = 'line';
        const length = new THREE.CylinderGeometry(0.022, 0.022, 1, 5).translate(0, 0.5, 0);
        for (let i = 0; i < ROPE_PARTS; i++) line.add(new THREE.Mesh(length, this.cord));
        m.add(coil, line);
      } else if (k.kind === 'puller') m = this.pullerMesh();
      else if (k.kind === 'bag') {
        // The lifting bag: rolled up and strapped when carried; laid, a tube squashed to its height (sized each frame by `bagShape`).
        m = new THREE.Group();
        const roll = new THREE.Mesh(new THREE.CylinderGeometry(0.13, 0.13, 0.5, 12).rotateZ(Math.PI / 2), this.rubber);
        roll.name = 'carried';
        roll.add(new THREE.Mesh(new THREE.TorusGeometry(0.135, 0.012, 4, 14).rotateY(Math.PI / 2).translate(0.12, 0, 0), this.web));
        roll.add(new THREE.Mesh(new THREE.TorusGeometry(0.135, 0.012, 4, 14).rotateY(Math.PI / 2).translate(-0.12, 0, 0), this.web));
        const laid = new THREE.Mesh(new THREE.CylinderGeometry(0.5, 0.5, 1, 18).rotateX(Math.PI / 2), this.rubber);
        laid.name = 'laid';
        m.add(roll, laid);
      }
      else {
        // The shovel: an ash shaft with a D grip at the hand, a steel blade at the far end (-z), and the spadeful on it when there is one.
        m = new THREE.Group();
        const shaft = new THREE.Mesh(new THREE.CylinderGeometry(0.018, 0.018, S.blade, 6).rotateX(Math.PI / 2).translate(0, 0, -S.blade / 2 + 0.1), this.wood);
        const grip = new THREE.Mesh(new THREE.BoxGeometry(0.12, 0.03, 0.03).translate(0, 0, 0.11), this.wood);
        const blade = new THREE.Mesh(new THREE.BoxGeometry(0.2, 0.012, 0.28).translate(0, -0.01, -S.blade), this.steel);
        const load = new THREE.Mesh(new THREE.SphereGeometry(0.1, 6, 4).scale(1, 0.55, 1.2).translate(0, 0.03, -S.blade), this.earth);
        load.name = 'load';
        m.add(shaft, grip, blade, load);
      }
      m.rotation.order = 'YXZ';
      this.meshes.set(k.id, m);
      this.group.add(m);
    }
    if (k.kind === 'plank') {
      const broken = k.health <= 0;
      if (broken !== this.brokenShown.has(k.id)) {
        (m as THREE.Mesh).geometry = broken ? this.snapped : this.whole;
        (m as THREE.Mesh).material = broken ? this.woodOld : this.wood;
        if (broken) this.brokenShown.add(k.id);
        else this.brokenShown.delete(k.id);
      }
    } else if (k.kind === 'ramp') {
      // (Bent past its rating: dull, and crushed lower.)
      const bent = k.health <= 0;
      (m as THREE.Mesh).material = bent ? this.rampBent : this.rampPaint;
      m.scale.y = bent ? 0.55 : 1;
    } else if (k.kind === 'shovel') {
      const load = m.getObjectByName('load');
      if (load) load.visible = k.full;
    } else if (k.kind === 'strap' || k.kind === 'lash') {
      m.getObjectByName('carried')!.visible = k.place !== 'rigged';
      m.getObjectByName('rigged')!.visible = k.place === 'rigged';
    } else if (k.kind === 'bag') {
      const lying = k.place === 'laid' || k.place === 'rigged' || (k.place === 'held' && !!k.down);
      m.getObjectByName('carried')!.visible = !lying;
      m.getObjectByName('laid')!.visible = lying;
      if (!lying) this.wire(k, null, null, 0, () => 0);
    } else if (k.kind === 'puller') {
      const slung = !!k.anchor && (k.place === 'rigged' || k.place === 'held');
      m.getObjectByName('carried')!.visible = !slung;
      m.getObjectByName('rigged')!.visible = slung;
      if (!slung) this.wire(k, null, null, 0, () => 0);
    }
    return m;
  }

  /**
   * The hand winch (sim/handWinch.ts). Carried: its body with the wire coiled beside it and the
   * lever's handle along it. Slung: its body along the wire (its -z toward the hook, its +z to the
   * tree, the sling between), the two levers standing up from it: `in` (the long one, with the
   * handle on it) and `out`, each turned about its pivot by `lever(k, which, angle)`.
   */
  private pullerMesh(): THREE.Object3D {
    const W = CONFIG.kit.puller;
    const m = new THREE.Group();
    const body = (): THREE.Group => {
      const g = new THREE.Group();
      g.add(new THREE.Mesh(new THREE.BoxGeometry(0.11, 0.15, 0.5), this.yellow));
      // Its two side plates' rims and the wire's guide at the front.
      g.add(new THREE.Mesh(new THREE.BoxGeometry(0.125, 0.03, 0.52).translate(0, 0.075, 0), this.steel));
      g.add(new THREE.Mesh(new THREE.CylinderGeometry(0.025, 0.025, 0.08, 8).rotateX(Math.PI / 2).translate(0, -0.02, -0.28), this.steel));
      return g;
    };
    const carried = new THREE.Group();
    carried.name = 'carried';
    carried.add(body());
    carried.add(new THREE.Mesh(new THREE.TorusGeometry(0.16, 0.03, 6, 14).rotateY(Math.PI / 2).translate(0.1, 0, 0), this.wireSteel));
    carried.add(new THREE.Mesh(new THREE.CylinderGeometry(0.016, 0.016, 0.7, 6).rotateX(Math.PI / 2).translate(-0.075, 0.03, 0), this.steel));
    const rigged = new THREE.Group();
    rigged.name = 'rigged';
    rigged.add(body());
    // The sling back to the tree: a short strap and the band round the trunk.
    rigged.add(new THREE.Mesh(new THREE.BoxGeometry(0.05, 0.012, 0.46).translate(0, 0, 0.47), this.web));
    // (Round the anchor, which is 0.7 m behind the body's middle: app/kitHands.ts scales it to the trunk.)
    const band = new THREE.Mesh(new THREE.TorusGeometry(0.2, 0.025, 5, 12).rotateX(Math.PI / 2), this.web);
    band.position.z = 0.7;
    band.name = 'band';
    rigged.add(band);
    for (const [name, z, len] of [['in', 0.1, W.lever], ['out', -0.1, 0.36]] as const) {
      const pivot = new THREE.Group();
      pivot.name = `lever-${name}`;
      pivot.position.set(0, 0.08, z);
      pivot.add(new THREE.Mesh(new THREE.CylinderGeometry(0.014, 0.014, len, 6).translate(0, len / 2, 0), this.steel));
      if (name === 'in') pivot.add(new THREE.Mesh(new THREE.CylinderGeometry(0.02, 0.02, 0.14, 8).rotateZ(Math.PI / 2).translate(0, len, 0), this.grip));
      else pivot.add(new THREE.Mesh(new THREE.SphereGeometry(0.03, 8, 6).translate(0, len, 0), this.grip));
      rigged.add(pivot);
    }
    m.add(carried, rigged);
    return m;
  }

  /** A laid lifting bag's tube, `width` across and `height` high, `length` long (its mesh is put at its middle on the ground by the app). */
  bagShape(k: KitPiece, width: number, height: number, length: number): void {
    const laid = this.mesh(k).getObjectByName('laid');
    if (!laid) return;
    laid.scale.set(width, height, length);
    laid.position.y = height / 2;
  }

  /** A slung hand winch's two levers turned about their pivots (rad, positive toward the hook). */
  levers(k: KitPiece, inAngle: number, outAngle: number): void {
    const m = this.mesh(k);
    m.getObjectByName('lever-in')!.rotation.x = -inAngle;
    m.getObjectByName('lever-out')!.rotation.x = -outAngle;
  }

  private readonly wires = new Map<string, THREE.Group>();

  /**
   * A hand winch's wire from `a` (its body's front) to `b` (the hook), sagging by `slack` m of
   * wire to spare (none: taut), never through the ground, with the hook at `b`; or none (`a` null).
   */
  wire(k: KitPiece, a: THREE.Vector3 | null, b: THREE.Vector3 | null, slack: number, surface: (x: number, z: number) => number): void {
    let g = this.wires.get(k.id);
    if (!a || !b) {
      if (g) g.visible = false;
      return;
    }
    if (!g) {
      g = new THREE.Group();
      // (A lifting bag's is its hose: thicker, black rubber, no hook.)
      const hose = k.kind === 'bag';
      const length = new THREE.CylinderGeometry(hose ? 0.022 : 0.0055, hose ? 0.022 : 0.0055, 1, hose ? 6 : 4).translate(0, 0.5, 0);
      for (let i = 0; i < ROPE_PARTS; i++) g.add(new THREE.Mesh(length, hose ? this.hoseRubber : this.wireSteel));
      const hook = new THREE.Mesh(new THREE.TorusGeometry(0.035, 0.01, 5, 10, Math.PI * 1.5), this.steel);
      hook.name = 'hook';
      hook.visible = !hose;
      g.add(hook);
      this.wires.set(k.id, g);
      this.group.add(g);
    }
    g.visible = true;
    const d = a.distanceTo(b);
    const sag = Math.sqrt(Math.max(0, slack) * (Math.max(0, slack) + 2 * d)) * 0.35;
    const p = new THREE.Vector3();
    const q = new THREE.Vector3();
    const up = new THREE.Vector3(0, 1, 0);
    const at = (i: number, out: THREE.Vector3): THREE.Vector3 => {
      const u = i / ROPE_PARTS;
      out.lerpVectors(a, b, u);
      out.y -= sag * 4 * u * (1 - u);
      if (i > 0 && i < ROPE_PARTS) out.y = Math.max(out.y, surface(out.x, out.z) + 0.02);
      return out;
    };
    at(0, p);
    for (let i = 1; i <= ROPE_PARTS; i++) {
      at(i, q);
      const part = g.children[i - 1];
      const len = p.distanceTo(q);
      part.position.copy(p);
      part.quaternion.setFromUnitVectors(up, q.clone().sub(p).multiplyScalar(1 / Math.max(1e-6, len)));
      part.scale.set(1, len, 1);
      p.copy(q);
    }
    g.getObjectByName('hook')!.position.copy(b);
  }

  /**
   * The rope drawn from `a` to `b` (world), hanging in a curve by what it has to spare of its
   * length, and never through the ground; or as its coil (`a` null), wherever its mesh is put.
   */
  rope(k: KitPiece, a: THREE.Vector3 | null, b: THREE.Vector3 | null, surface: (x: number, z: number) => number): void {
    const m = this.mesh(k);
    const coil = m.getObjectByName('coil')!;
    const line = m.getObjectByName('line')!;
    coil.visible = !a || !b;
    line.visible = !!a && !!b;
    if (!a || !b) return;
    m.position.set(0, 0, 0);
    m.quaternion.identity();
    const d = a.distanceTo(b);
    const slack = Math.max(0, CONFIG.kit.rope.length - d);
    const sag = Math.sqrt(slack * (slack + 2 * d)) * 0.35;
    const p = new THREE.Vector3();
    const q = new THREE.Vector3();
    const up = new THREE.Vector3(0, 1, 0);
    const at = (i: number, out: THREE.Vector3): THREE.Vector3 => {
      const u = i / ROPE_PARTS;
      out.lerpVectors(a, b, u);
      out.y -= sag * 4 * u * (1 - u);
      if (i > 0 && i < ROPE_PARTS) out.y = Math.max(out.y, surface(out.x, out.z) + 0.03);
      return out;
    };
    at(0, p);
    for (let i = 1; i <= ROPE_PARTS; i++) {
      at(i, q);
      const part = line.children[i - 1];
      const len = p.distanceTo(q);
      part.position.copy(p);
      part.quaternion.setFromUnitVectors(up, q.clone().sub(p).multiplyScalar(1 / Math.max(1e-6, len)));
      part.scale.set(1, len, 1);
      p.copy(q);
    }
  }

  /** Meshes for pieces that are no longer in the world (a new game) go. */
  /**
   * A piece's shape as it is carried, on its own (not in the world): for its picture in the
   * inventory panel (App.itemIcon). It shares this view's geometries: never dispose them.
   */
  model(kind: KitPiece['kind']): THREE.Object3D {
    const id = `icon:${kind}`;
    const m = this.mesh({ id, kind, place: 'stowed', on: '', holder: null, hand: 1, at: [0, 0], yaw: 0, health: 1, sink: 0, load: 0, full: false, last: -9, anchor: null, ends: [null, null] });
    const line = m.getObjectByName('line');
    if (line) line.visible = false;
    // (Out of the world again: only this picture's own piece.)
    this.group.remove(m);
    this.meshes.delete(id);
    const w = this.wires.get(id);
    if (w) {
      this.group.remove(w);
      this.wires.delete(id);
    }
    return m;
  }

  prune(kit: Record<string, KitPiece>): void {
    for (const [id, m] of this.meshes) {
      if (kit[id]) continue;
      this.group.remove(m);
      this.meshes.delete(id);
      this.brokenShown.delete(id);
      const w = this.wires.get(id);
      if (w) {
        this.group.remove(w);
        this.wires.delete(id);
      }
    }
  }
}
