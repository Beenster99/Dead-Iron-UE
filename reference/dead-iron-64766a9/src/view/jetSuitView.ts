import * as THREE from 'three';
import { CONFIG } from '../config';
import { thrustAt } from '../jetsuit/flight';
import type { PlayerPose, WorldState } from '../sim/world';
import { flatMaterial, mergeParts } from './geometry';
import { armPodParts, BACK_NOZZLES, backUnitParts, POD_NOZZLE } from './jetSuitModel';

/**
 * THE JET SUIT, WORN (docs/JET_SUIT_PLAN.md): for each player wearing one, its back unit on their
 * back, a pod on each forearm and the flames out of its exhausts, as long as the thrust. Six draw
 * calls a suit worn (the back, two pods, three flames), none while nobody wears one.
 *
 * Your own is placed by the game (`Pose`: where you are and where your hands point); everyone
 * else's from their pose: the back below and behind their head, the pods on their VR hands (a
 * desktop player's at their sides, pointing down), the flames from `PlayerPose.jet`.
 */
export interface Pose {
  pos: THREE.Vector3;
  quat: THREE.Quaternion;
}
export interface SuitPose {
  back: Pose | null;
  pods: [Pose | null, Pose | null];
  /** The spools [left arm, right arm, back], 0..1. */
  spool: readonly number[];
  lit: boolean;
}

let shared: THREE.Material | null = null;
const solid = (): THREE.Material => (shared ??= flatMaterial());
let flameMat: THREE.MeshBasicMaterial | null = null;
const flame = (): THREE.MeshBasicMaterial =>
  (flameMat ??= new THREE.MeshBasicMaterial({ color: 0xffb35a, transparent: true, opacity: 0.75, blending: THREE.AdditiveBlending, depthWrite: false, fog: false }));

/** A flame's cone: wide at its root, a unit long down -y (or -z), at each of `at` across (x, z); scaled by the thrust along its length. */
function cone(at: readonly number[][], along: 'y' | 'z'): THREE.BufferGeometry {
  const F = CONFIG.jetSuit.flame;
  const parts: THREE.BufferGeometry[] = [];
  for (const p of at) {
    // (A cone's point is at its top: turned over, the point is down, then its base put at the root.)
    const g = new THREE.ConeGeometry(F.radius, 1, 10, 1, true).rotateX(Math.PI).translate(0, -0.5, 0);
    if (along === 'z') g.rotateX(Math.PI / 2);
    parts.push(g.translate(p[0], 0, p[2]));
  }
  const geo = parts.length === 1 ? parts[0] : mergeGeos(parts);
  return geo;
}
function mergeGeos(gs: THREE.BufferGeometry[]): THREE.BufferGeometry {
  const pos: number[] = [];
  const idx: number[] = [];
  for (const g of gs) {
    const base = pos.length / 3;
    const p = g.getAttribute('position');
    for (let i = 0; i < p.count; i++) pos.push(p.getX(i), p.getY(i), p.getZ(i));
    const ix = g.getIndex();
    if (ix) for (let i = 0; i < ix.count; i++) idx.push(base + ix.getX(i));
  }
  const out = new THREE.BufferGeometry();
  out.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  out.setIndex(idx);
  return out;
}

class Worn {
  readonly back: THREE.Mesh;
  readonly pods: [THREE.Mesh, THREE.Mesh];
  readonly flames: [THREE.Mesh, THREE.Mesh, THREE.Mesh];
  constructor(group: THREE.Group, geos: Geos) {
    this.back = new THREE.Mesh(geos.back, solid());
    this.pods = [new THREE.Mesh(geos.podL, solid()), new THREE.Mesh(geos.podR, solid())];
    // (The back's two flames are one mesh: they share a spool.)
    this.flames = [new THREE.Mesh(geos.podFlame, flame()), new THREE.Mesh(geos.podFlame, flame()), new THREE.Mesh(geos.backFlame, flame())];
    for (const f of this.flames) {
      f.userData.noShadow = true;
      f.userData.noInk = true;
      f.renderOrder = 2;
    }
    // (Each flame mesh at its nozzle, so its length scales from there.)
    this.flames[0].position.set(...POD_NOZZLE);
    this.flames[1].position.set(...POD_NOZZLE);
    this.flames[2].position.set(0, BACK_NOZZLES[0][1], 0);
    this.pods[0].add(this.flames[0]);
    this.pods[1].add(this.flames[1]);
    this.back.add(this.flames[2]);
    group.add(this.back, this.pods[0], this.pods[1]);
  }
  remove(): void {
    this.back.removeFromParent();
    this.pods[0].removeFromParent();
    this.pods[1].removeFromParent();
  }
}
interface Geos {
  back: THREE.BufferGeometry;
  podL: THREE.BufferGeometry;
  podR: THREE.BufferGeometry;
  podFlame: THREE.BufferGeometry;
  backFlame: THREE.BufferGeometry;
}

const tmpE = new THREE.Euler(0, 0, 0, 'YXZ');
const tmpQ = new THREE.Quaternion();
const tmpV = new THREE.Vector3();
const DOWN_POD = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(1, 0, 0), -Math.PI / 2);

export class JetSuitView {
  readonly group = new THREE.Group();
  private readonly worn = new Map<string, Worn>();
  private geos: Geos | null = null;

  constructor(scene: THREE.Object3D) {
    this.group.name = 'jet suits';
    scene.add(this.group);
  }

  private geometry(): Geos {
    return (this.geos ??= {
      back: mergeParts(backUnitParts()),
      podL: mergeParts(armPodParts(true)),
      podR: mergeParts(armPodParts(false)),
      podFlame: cone([[0, 0, 0]], 'z'),
      backFlame: cone(BACK_NOZZLES, 'y'),
    });
  }

  /** Where someone else's suit is, from their pose. */
  static fromPose(p: PlayerPose, out: SuitPose): SuitPose {
    const h = p.head;
    tmpQ.set(h[3], h[4], h[5], h[6]);
    tmpE.setFromQuaternion(tmpQ, 'YXZ');
    const yaw = tmpE.y;
    const body = new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), yaw);
    const back = out.back ?? { pos: new THREE.Vector3(), quat: new THREE.Quaternion() };
    back.pos.set(0, -0.42, 0.13).applyQuaternion(body).add(tmpV.set(h[0], h[1], h[2]));
    back.quat.copy(body);
    out.back = back;
    for (const [i, hand, q, side] of [[0, p.left, p.leftQ, -1], [1, p.right, p.rightQ, 1]] as const) {
      const pod = out.pods[i] ?? { pos: new THREE.Vector3(), quat: new THREE.Quaternion() };
      if (hand && q) {
        pod.pos.set(hand[0], hand[1], hand[2]);
        pod.quat.set(q[0], q[1], q[2], q[3]);
      } else {
        // (A desktop player: at their sides, pointing down.)
        pod.pos.set(side * 0.3, -0.85, -0.05).applyQuaternion(body).add(tmpV.set(h[0], h[1], h[2]));
        pod.quat.copy(body).multiply(DOWN_POD);
      }
      out.pods[i] = pod;
    }
    out.spool = p.jet ?? [0, 0, 0];
    out.lit = !!p.jet;
    return out;
  }

  /** Each frame: every suit worn, drawn. `mine`: your own (null: not drawn here), others from their poses. */
  update(state: WorldState, me: string, mine: SuitPose | null, time: number): void {
    const wearers = new Set<string>();
    for (const it of Object.values(state.items)) if (it.kind === 'jetsuit' && it.place === 'worn' && it.holder) wearers.add(it.holder);
    for (const [id, w] of this.worn) if (!wearers.has(id)) {
      w.remove();
      this.worn.delete(id);
    }
    for (const id of wearers) {
      let pose: SuitPose | null = null;
      if (id === me) pose = mine;
      else {
        const p = state.players[id]?.pose;
        if (p) pose = JetSuitView.fromPose(p, (this.others.get(id) ?? this.others.set(id, { back: null, pods: [null, null], spool: [0, 0, 0], lit: false }).get(id))!);
      }
      let w = this.worn.get(id);
      if (!pose) {
        if (w) {
          w.back.visible = w.pods[0].visible = w.pods[1].visible = false;
        }
        continue;
      }
      if (!w) this.worn.set(id, (w = new Worn(this.group, this.geometry())));
      this.place(w, pose, time);
    }
  }
  private readonly others = new Map<string, SuitPose>();

  /**
   * Everyone else's suit worn now, for its sound (audio/jetSuitAudio.ts): where its back unit is
   * and its spools, as last placed by `update`. Your own is the caller's to add.
   */
  othersHeard(me: string, out: { id: string; pos: THREE.Vector3; spool: readonly number[]; lit: boolean }[]): void {
    for (const [id, w] of this.worn) {
      if (id === me) continue;
      const p = this.others.get(id);
      if (!p || !w.back.visible) continue;
      out.push({ id, pos: w.back.position, spool: p.spool, lit: p.lit });
    }
  }

  private place(w: Worn, s: SuitPose, time: number): void {
    const L = CONFIG.jetSuit.flame.length;
    const set = (m: THREE.Object3D, p: Pose | null) => {
      m.visible = !!p;
      if (p) {
        m.position.copy(p.pos);
        m.quaternion.copy(p.quat);
      }
    };
    set(w.back, s.back);
    set(w.pods[0], s.pods[0]);
    set(w.pods[1], s.pods[1]);
    for (let g = 0; g < 3; g++) {
      const f = w.flames[g];
      const frac = s.lit ? thrustAt(s.spool[g] ?? 0, 1) : 0;
      f.visible = frac > 0.005;
      if (!f.visible) continue;
      // (A flicker, and wider and shorter at idle: a small turbine's blue-orange cone.)
      const k = (0.25 + 0.75 * frac) * L * (0.92 + 0.08 * Math.sin(time * 47 + g * 2.1) * Math.sin(time * 31 + g));
      if (g < 2) f.scale.set(1, 1, k);
      else f.scale.set(1, k, 1);
    }
  }
}
