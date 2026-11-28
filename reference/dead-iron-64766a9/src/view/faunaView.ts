import * as THREE from 'three';
import { CONFIG } from '../config';
import { DAY } from './skyView';
import { groundHeight, softnessAt } from '../sim/terrain';
import { REGION } from '../world/region';
import { flatMaterial, mergeParts, part } from './geometry';
import { len2 } from '../core/math';

/**
 * Animals, for the life of the place (CONFIG.scenery.fauna). Herds graze about the
 * estate and run from a truck or a person that comes near; birds wheel overhead. They are
 * drawn only: not solid, not part of the world's state, and each player sees their own (two
 * players will not see the same deer in the same place). Each country has its own animals
 * (`fauna.kinds`: the Sierra's mule deer and black bears, the Rockies' elk and bighorn): one draw
 * call for each kind and one for the birds.
 */
const F = CONFIG.scenery.fauna;

interface Herd {
  x: number;
  z: number;
  /** Where it grazes, and where it is running to (null: grazing). */
  homeX: number;
  homeZ: number;
  flee: { x: number; z: number } | null;
  /** Each animal's place in the herd (m from its middle), heading, and the phase of its step. */
  animals: { ox: number; oz: number; yaw: number; step: number; x: number; z: number }[];
  /** Which kind (its mesh), and how fast it runs, times `fauna.run`. */
  kind: number;
  run: number;
}

/** A small seeded random number generator, so an estate's herds start in the same places each visit. */
function random(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

const UP = new THREE.Vector3(0, 1, 0);

/** A kind of animal in a country's herds (CONFIG.scenery.fauna.kinds). */
export interface FaunaKind {
  /** Its shape: animalShape. */
  animal: string;
  /** How many herds (on the light tier), and how many in each. */
  herds: number;
  size: number;
  coat: number;
  /** Ground steeper than this it does not graze on (rise over run; 0.3 if not said). */
  steep?: number;
  /** Only above or below this height (m above the sea): a llama on the puna, a bear in the woods. */
  above?: number;
  below?: number;
  /** How fast it runs, times `fauna.run` (1 if not said). */
  run?: number;
}

const box = (w: number, h: number, d: number, x: number, y: number, z: number, c: number, tilt = 0): THREE.BufferGeometry =>
  part(new THREE.BoxGeometry(w, h, d).rotateX(tilt).translate(x, y, z), c);

/** Four legs `len` long and `t` thick, `w` apart side to side and `l` fore and aft. */
const legs = (len: number, t: number, w: number, l: number, c: number): THREE.BufferGeometry[] =>
  [-w / 2, w / 2].flatMap((x) => [-l / 2, l / 2].map((z) => box(t, len, t, x, len / 2, z, c)));

/**
 * Each animal as a few boxes (one merged shape; forward is -z, feet at 0), near its real size:
 *   deer    red deer, about 1.1 m at the shoulder, a pale rump (the old estates').
 *   mule    mule deer of the American West: a little smaller and greyer, big ears, a white rump and black-tipped tail.
 *   elk     wapiti, 1.5 m at the shoulder: a dark mane and neck, a straw rump, antlers.
 *   sheep   bighorn sheep: stocky on short legs, a white muzzle and rump, horns curled round the ears.
 *   bear    black bear (a brown or cinnamon coat as often as black in the Sierra): heavy, low, a shoulder hump.
 *   llama   llama of the Altiplano: a long upright neck, a small head with tall ears, thick wool.
 */
function animalShape(animal: string, coat: number): THREE.BufferGeometry {
  const pale = 0xd9cfbe;
  switch (animal) {
    case 'mule':
      return mergeParts([
        box(0.4, 0.46, 1.05, 0, 0.9, 0, coat),
        box(0.18, 0.5, 0.2, 0, 1.24, -0.58, coat, -0.5),
        box(0.18, 0.18, 0.34, 0, 1.48, -0.8, coat),
        box(0.08, 0.2, 0.04, -0.15, 1.62, -0.72, coat, 0.3),
        box(0.08, 0.2, 0.04, 0.15, 1.62, -0.72, coat, 0.3),
        box(0.42, 0.3, 0.06, 0, 0.98, 0.53, 0xeee8dc),
        box(0.06, 0.12, 0.05, 0, 0.92, 0.57, 0x1c1a18),
        ...legs(0.68, 0.09, 0.28, 0.8, coat),
      ]);
    case 'elk':
      return mergeParts([
        box(0.55, 0.68, 1.6, 0, 1.3, 0, coat),
        box(0.3, 0.75, 0.32, 0, 1.78, -0.85, 0x4a3424, -0.55),
        box(0.26, 0.26, 0.5, 0, 2.12, -1.16, 0x4a3424),
        box(0.56, 0.4, 0.08, 0, 1.36, 0.8, 0xcdb88a),
        // (Antlers: a beam back over the neck each side and three tines up off it.)
        ...[-1, 1].flatMap((s) => [
          box(0.05, 0.05, 0.75, s * 0.2, 2.5, -0.95, 0xc9b99a, 0.6),
          ...[-1.2, -0.95, -0.7].map((z) => box(0.04, 0.3, 0.04, s * 0.22, 2.6 + (z + 1.2) * 0.35, z, 0xc9b99a)),
        ]),
        ...legs(0.95, 0.12, 0.36, 1.2, 0x4a3424),
      ]);
    case 'sheep':
      return mergeParts([
        box(0.46, 0.52, 0.95, 0, 0.78, 0, coat),
        box(0.2, 0.36, 0.22, 0, 1.02, -0.52, coat, -0.4),
        box(0.2, 0.2, 0.3, 0, 1.18, -0.68, coat),
        box(0.14, 0.12, 0.1, 0, 1.13, -0.84, 0xe4dccb),
        box(0.44, 0.34, 0.06, 0, 0.8, 0.48, 0xe4dccb),
        // (The ram's horns: back, down and forward round the ear.)
        ...[-1, 1].flatMap((s) => [
          box(0.09, 0.09, 0.2, s * 0.13, 1.3, -0.62, 0xa89a7a),
          box(0.09, 0.2, 0.09, s * 0.17, 1.2, -0.5, 0xa89a7a),
          box(0.09, 0.09, 0.16, s * 0.17, 1.08, -0.58, 0xa89a7a),
        ]),
        ...legs(0.55, 0.09, 0.28, 0.7, coat),
      ]);
    case 'bear':
      return mergeParts([
        box(0.7, 0.72, 1.45, 0, 0.78, 0, coat),
        box(0.56, 0.22, 0.4, 0, 1.18, -0.38, coat),
        box(0.4, 0.38, 0.38, 0, 0.88, -0.88, coat),
        box(0.2, 0.18, 0.2, 0, 0.82, -1.14, 0x8a6a4c),
        box(0.1, 0.1, 0.06, -0.15, 1.1, -0.82, coat),
        box(0.1, 0.1, 0.06, 0.15, 1.1, -0.82, coat),
        ...legs(0.5, 0.2, 0.44, 1.05, coat),
      ]);
    case 'llama':
      return mergeParts([
        box(0.46, 0.5, 1.1, 0, 1.08, 0, coat),
        box(0.2, 0.75, 0.2, 0, 1.6, -0.5, coat),
        box(0.2, 0.22, 0.36, 0, 2.02, -0.6, coat),
        box(0.06, 0.2, 0.04, -0.07, 2.22, -0.5, coat),
        box(0.06, 0.2, 0.04, 0.07, 2.22, -0.5, coat),
        box(0.12, 0.2, 0.12, 0, 1.25, 0.56, coat),
        ...legs(0.85, 0.09, 0.26, 0.85, coat),
      ]);
    default:
      // A deer: body, neck and head, four legs, a pale rump. About 1.1 m at the shoulder.
      return mergeParts([
        part(new THREE.BoxGeometry(0.42, 0.5, 1.15).translate(0, 0.95, 0), coat),
        part(new THREE.BoxGeometry(0.2, 0.55, 0.22).rotateX(-0.5).translate(0, 1.32, -0.62), coat),
        part(new THREE.BoxGeometry(0.2, 0.2, 0.36).translate(0, 1.58, -0.86), coat),
        part(new THREE.BoxGeometry(0.44, 0.28, 0.06).translate(0, 1.02, 0.58), pale),
        ...[-0.15, 0.15].flatMap((x) => [-0.42, 0.42].map((z) => part(new THREE.BoxGeometry(0.1, 0.72, 0.1).translate(x, 0.36, z), coat))),
      ]);
  }
}

export class FaunaView {
  readonly group = new THREE.Group();
  private readonly herds: Herd[] = [];
  /** One instanced mesh for each kind of animal: a draw call each. */
  private readonly meshes: THREE.InstancedMesh[];
  private readonly counts: number[];
  private readonly birdColour: THREE.Color;
  private readonly birds: THREE.InstancedMesh;
  private readonly flocks: { x: number; z: number; y: number; r: number; speed: number; phase: number }[] = [];
  private readonly m = new THREE.Matrix4();
  private readonly q = new THREE.Quaternion();
  private readonly p = new THREE.Vector3();
  private readonly s = new THREE.Vector3(1, 1, 1);
  private t = 0;

  constructor() {
    let seed = 7;
    for (const ch of REGION.name) seed = (Math.imul(seed, 31) + ch.charCodeAt(0)) | 0;
    const rnd = random(seed);
    const halfX = REGION.sizeX / 2 - 60;
    const halfZ = REGION.sizeZ / 2 - 60;
    // (The country's animals: `fauna.kinds`, each its own herds; none given, the red deer of the old estates.
    // The tier's `herds` scales them all, as it did the deer: 8 is the light tier's.)
    const kinds: FaunaKind[] = F.kinds.length ? F.kinds : [{ animal: 'deer', herds: F.herds, size: F.herdSize, coat: F.deer }];
    const scale = F.kinds.length ? F.herds / 8 : 1;
    const shapes: THREE.BufferGeometry[] = [];
    for (const kind of kinds) {
      const shape = animalShape(kind.animal, kind.coat);
      const want = Math.round(kind.herds * scale);
      // (The same ground the herds stand on: gentle (or steep, for those that climb), not bog, away from the yard, in their own band of height.)
      const steep = kind.steep ?? 0.3;
      for (let k = 0, tries = 0; k < want && tries < 400; tries++) {
        const x = (rnd() * 2 - 1) * halfX;
        const z = (rnd() * 2 - 1) * halfZ;
        const slope = len2(groundHeight(x + 6, z) - groundHeight(x - 6, z), groundHeight(x, z + 6) - groundHeight(x, z - 6)) / 12;
        if (slope > steep || softnessAt(x, z) > 0.6 || len2(x - REGION.start.x, z - REGION.start.z) < 150) continue;
        const y = groundHeight(x, z) + (REGION.datum ?? 0);
        if (kind.above != null && y < kind.above) continue;
        if (kind.below != null && y > kind.below) continue;
        const animals = Array.from({ length: kind.size }, () => {
          const a = rnd() * Math.PI * 2;
          const d = (kind.size > 1 ? 3 : 0) + rnd() * F.graze * (kind.size > 1 ? 1 : 0.3);
          return { ox: Math.cos(a) * d, oz: Math.sin(a) * d, yaw: rnd() * 6.28, step: rnd() * 6.28, x: x + Math.cos(a) * d, z: z + Math.sin(a) * d };
        });
        this.herds.push({ x, z, homeX: x, homeZ: z, flee: null, animals, kind: shapes.length, run: kind.run ?? 1 });
        k++;
      }
      shapes.push(shape);
    }
    this.meshes = shapes.map((shape, i) => {
      const n = this.herds.filter((h) => h.kind === i).reduce((s, h) => s + h.animals.length, 0);
      const mesh = new THREE.InstancedMesh(shape, flatMaterial(), Math.max(1, n));
      mesh.frustumCulled = false;
      mesh.name = kinds[i].animal;
      mesh.count = 0;
      return mesh;
    });
    this.counts = this.meshes.map(() => 0);
    // A bird: two wings in a shallow V, seen from below as a dark tick.
    const wing = new THREE.BufferGeometry();
    wing.setAttribute('position', new THREE.Float32BufferAttribute([0, 0, -0.25, -1.1, 0.25, 0.1, 0, 0, 0.3, 0, 0, -0.25, 0, 0, 0.3, 1.1, 0.25, 0.1].map((v) => v * F.birdSpan), 3));
    this.birdColour = new THREE.Color(F.bird);
    this.birds = new THREE.InstancedMesh(wing, new THREE.MeshBasicMaterial({ color: F.bird, side: THREE.DoubleSide }), F.flocks * F.flockSize);
    this.birds.frustumCulled = false;
    this.birds.name = 'birds';
    for (let k = 0; k < F.flocks; k++) {
      const x = (rnd() * 2 - 1) * halfX;
      const z = (rnd() * 2 - 1) * halfZ;
      this.flocks.push({ x, z, y: groundHeight(x, z) + F.height[0] + rnd() * (F.height[1] - F.height[0]), r: F.circle[0] + rnd() * (F.circle[1] - F.circle[0]), speed: (0.12 + rnd() * 0.1) * (rnd() < 0.5 ? 1 : -1), phase: rnd() * 6.28 });
    }
    this.group.add(...this.meshes, this.birds);
  }

  /** Each frame. `near`: where the trucks and the people are (the deer run from them). */
  update(dt: number, near: { x: number; z: number }[]): void {
    // (The birds make their own colour: dark against the night sky.)
    (this.birds.material as THREE.MeshBasicMaterial).color.copy(this.birdColour).multiplyScalar(DAY.value);
    this.t += dt;
    const up = UP;
    this.counts.fill(0);
    for (const h of this.herds) {
      // Whatever is nearest the herd, and how near.
      let threat: { x: number; z: number } | null = null;
      let d = Infinity;
      for (const n of near) {
        const q = len2(n.x - h.x, n.z - h.z);
        if (q < d) [d, threat] = [q, n];
      }
      if (threat && d < F.shy) h.flee = threat;
      if (h.flee && (!threat || d > F.safe)) {
        // Far enough: this is where it grazes now.
        h.flee = null;
        h.homeX = h.x;
        h.homeZ = h.z;
      }
      let speed = 0;
      if (h.flee && threat) {
        const ax = h.x - threat.x;
        const az = h.z - threat.z;
        const l = len2(ax, az) || 1;
        const run = F.run * h.run;
        h.x = Math.min(REGION.sizeX / 2 - 20, Math.max(-REGION.sizeX / 2 + 20, h.x + (ax / l) * run * dt));
        h.z = Math.min(REGION.sizeZ / 2 - 20, Math.max(-REGION.sizeZ / 2 + 20, h.z + (az / l) * run * dt));
        speed = run;
      }
      for (const a of h.animals) {
        // Grazing, each drifts slowly about its place in the herd; running, each keeps its place.
        const wander = h.flee ? 0 : 1;
        const tx = h.x + a.ox + Math.sin(this.t * 0.05 + a.step) * 4 * wander;
        const tz = h.z + a.oz + Math.cos(this.t * 0.04 + a.step * 1.7) * 4 * wander;
        const dx = tx - a.x;
        const dz = tz - a.z;
        const gap = len2(dx, dz);
        const pace = Math.min(gap / Math.max(dt, 1e-3), h.flee ? F.run * h.run * 1.25 : 0.6);
        if (gap > 0.05) {
          a.x += (dx / gap) * pace * dt;
          a.z += (dz / gap) * pace * dt;
          const want = Math.atan2(-dx, -dz);
          let turn = want - a.yaw;
          turn = Math.atan2(Math.sin(turn), Math.cos(turn));
          a.yaw += turn * Math.min(1, dt * 4);
        }
        a.step += pace * dt * 2.2;
        // (A bound as it runs.)
        const bound = speed > 1 ? Math.abs(Math.sin(a.step)) * 0.25 : 0;
        this.p.set(a.x, groundHeight(a.x, a.z) + bound, a.z);
        this.q.setFromAxisAngle(up, a.yaw);
        this.m.compose(this.p, this.q, this.s);
        this.meshes[h.kind].setMatrixAt(this.counts[h.kind]++, this.m);
      }
    }
    for (let k = 0; k < this.meshes.length; k++) {
      this.meshes[k].count = this.counts[k];
      this.meshes[k].instanceMatrix.needsUpdate = true;
    }
    let b = 0;
    for (const f of this.flocks) {
      for (let k = 0; k < F.flockSize; k++) {
        const a = f.phase + this.t * f.speed + k * 0.5;
        const r = f.r * (0.8 + 0.08 * k);
        this.p.set(f.x + Math.cos(a) * r, f.y + Math.sin(this.t * 0.2 + k) * 6 + k * 2, f.z + Math.sin(a) * r);
        this.q.setFromAxisAngle(up, -a + (f.speed > 0 ? Math.PI : 0));
        // (The wings beat: the V opens and closes.)
        this.s.set(1, 0.4 + 1.6 * Math.abs(Math.sin(this.t * 3.5 + k * 1.3 + f.phase)), 1);
        this.m.compose(this.p, this.q, this.s);
        this.birds.setMatrixAt(b++, this.m);
      }
    }
    this.s.set(1, 1, 1);
    this.birds.instanceMatrix.needsUpdate = true;
  }
}
