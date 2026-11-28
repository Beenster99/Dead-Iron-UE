import * as THREE from 'three';
import { CONFIG } from '../config';
import { REGION } from '../world/region';
import { groundHeight } from '../sim/terrain';
import { flatMaterial, mergeParts, part } from './geometry';
import { withSway } from './treeSway';
import { len2 } from '../core/math';

/**
 * THE PC'S TREES (docs/PC_SCENERY_PLAN.md stage PC3; CONFIG.trees, `look` 'rich' on the PC tier).
 *
 * The estate's trees (REGION.trees: where each stands and its size, the same as the
 * simulation's solid trunks and winch anchors) drawn as kinds of tree, not one cone:
 * - Sitka spruce, the plantation conifer: drooping tiers, ragged;
 * - Scots pine: a long bare red-brown trunk and a flat, broken crown;
 * - birch: a slim white trunk with dark bands and a light, open crown;
 * - oak: a thick trunk with limbs and a broad, heavy crown;
 * - rowan: small, a rounded crown and its red berries.
 * Which kinds grow where is the country's (`CONFIG.scenery.treeMix`, laid over by each biome);
 * which kind each tree is comes from a hash of where it stands, so every player sees the same.
 *
 * Three bands by distance from you, each one copy per tree of its kind (one draw per kind per band):
 * - `near` m: the full shapes (100 to 200 triangles), swaying in the wind (view/treeSway.ts),
 *   and the only ones that cast shadows (they cover the sun's shadow map);
 * - out to `CONFIG.terrain.treeRange`: a simple shape of each kind (20 to 30 triangles);
 * - out to `far`: a few triangles each, so the forest goes on to the haze instead of stopping.
 * The bands are sorted again when you have moved `resort` m. Drawing only.
 */

type Kind = 'spruce' | 'pine' | 'birch' | 'oak' | 'rowan';
const KINDS: Kind[] = ['spruce', 'pine', 'birch', 'oak', 'rowan'];

/** A cheap repeatable number in 0..1 from a place (and a salt). */
const hash = (x: number, z: number, salt = 0): number => {
  const s = Math.sin(x * 12.9898 + z * 78.233 + salt * 37.719) * 43758.5453;
  return s - Math.floor(s);
};

/** Each point's sway weight: 0 below `from` m up the tree, rising to 1 at its top. */
function addSway(g: THREE.BufferGeometry, from: number): THREE.BufferGeometry {
  const pos = g.attributes.position;
  let top = 0;
  for (let i = 0; i < pos.count; i++) top = Math.max(top, pos.getY(i));
  const w = new Float32Array(pos.count);
  for (let i = 0; i < pos.count; i++) w[i] = Math.max(0, Math.min(1, (pos.getY(i) - from) / Math.max(0.1, top - from)));
  g.setAttribute('sway', new THREE.BufferAttribute(w, 1));
  return g;
}

/** A clump of foliage: a twenty-sided lump, stretched, its points pushed in and out a little so no two look alike. */
function clump(r: [number, number, number], at: [number, number, number], colour: THREE.Color, seed: number): THREE.BufferGeometry {
  const g = new THREE.IcosahedronGeometry(1, 0).toNonIndexed();
  const p = g.attributes.position;
  for (let i = 0; i < p.count; i++) {
    const k = 0.82 + 0.36 * hash(p.getX(i) * 3.1, p.getZ(i) * 2.7 + p.getY(i), seed);
    p.setXYZ(i, p.getX(i) * r[0] * k, p.getY(i) * r[1] * k, p.getZ(i) * r[2] * k);
  }
  return part(g.translate(...at), colour);
}

/** A trunk or limb: an open tube from `a` to `b`. */
function limb(a: THREE.Vector3, b: THREE.Vector3, r0: number, r1: number, sides: number, colour: number | THREE.Color): THREE.BufferGeometry {
  const len = a.distanceTo(b);
  const g = new THREE.CylinderGeometry(r1, r0, len, sides, 1, true).translate(0, len / 2, 0);
  g.applyQuaternion(new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), b.clone().sub(a).normalize()));
  return part(g.translate(a.x, a.y, a.z), colour);
}
const V = (x: number, y: number, z: number) => new THREE.Vector3(x, y, z);

/** The three shapes of each kind (full, simple, far), in the colours of this country. */
function shapes(kind: Kind): [THREE.BufferGeometry, THREE.BufferGeometry, THREE.BufferGeometry] {
  const S = CONFIG.scenery;
  const T = CONFIG.trees.colours;
  const leaf = new THREE.Color(S.leaf);
  const tier = S.conifer.map((c) => new THREE.Color(c));
  const shade = (c: THREE.Color, k: number, warm = 0): THREE.Color => c.clone().multiplyScalar(k).offsetHSL(warm, 0, 0);
  if (kind === 'spruce') {
    // Six drooping tiers, each a ragged skirt of eight points, narrowing to the leader.
    const parts = [limb(V(0, 0, 0), V(0, 3.2, 0), 0.22, 0.12, 6, S.bark)];
    for (let i = 0; i < 6; i++) {
      const u = i / 5;
      const r = 2.0 * (1 - u * 0.82);
      const h = 2.4 - u * 0.9;
      const y = 1.9 + i * 1.12;
      const g = new THREE.ConeGeometry(r, h, 8, 2, true).toNonIndexed();
      const p = g.attributes.position;
      for (let k = 0; k < p.count; k++) {
        const out = len2(p.getX(k), p.getZ(k)) / r;
        const j = 0.85 + 0.3 * hash(p.getX(k) * 5.3, p.getZ(k) * 4.1, i);
        // (The rim hangs: its outer points drop.)
        p.setXYZ(k, p.getX(k) * j, p.getY(k) - out * out * 0.35 * h, p.getZ(k) * j);
      }
      parts.push(part(g.translate(0, y + h / 2, 0), tier[Math.min(2, Math.floor(u * 2.99))]));
    }
    const simple = mergeParts([
      part(new THREE.CylinderGeometry(0.12, 0.2, 2.2, 4, 1, true).translate(0, 1.1, 0), S.bark),
      part(new THREE.ConeGeometry(1.7, 4.2, 6, 1, true).translate(0, 3.6, 0), tier[0]),
      part(new THREE.ConeGeometry(1.25, 3.6, 6, 1, true).translate(0, 5.9, 0), tier[1]),
      part(new THREE.ConeGeometry(0.75, 2.8, 6, 1, true).translate(0, 7.8, 0), tier[2]),
    ]);
    return [addSway(mergeParts(parts), 1.5), simple, (mergeParts([part(new THREE.ConeGeometry(1.7, 8.2, 4, 1, true).translate(0, 4.9, 0), tier[1])]))];
  }
  if (kind === 'pine') {
    // A long bare trunk with a kink, two bare limbs, and a flat crown in broken lumps.
    const bark = new THREE.Color(T.pineBark);
    const crown = shade(tier[1], 0.95, -0.02);
    const parts = [limb(V(0, 0, 0), V(0.15, 4.2, 0.05), 0.24, 0.17, 6, bark), limb(V(0.15, 4.2, 0.05), V(-0.1, 7.0, 0.1), 0.17, 0.1, 6, bark)];
    parts.push(limb(V(0.1, 5.6, 0), V(1.4, 6.6, 0.3), 0.07, 0.04, 4, bark), limb(V(-0.05, 6.2, 0.05), V(-1.3, 7.1, -0.4), 0.07, 0.04, 4, bark));
    for (const [x, y, z, r, s] of [[0, 7.6, 0, 1.7, 1], [1.4, 6.9, 0.3, 1.2, 2], [-1.3, 7.3, -0.4, 1.3, 3], [0.4, 8.4, -0.5, 1.1, 4]] as const) parts.push(clump([r, r * 0.45, r * 0.9], [x, y, z], crown, s));
    const simple = mergeParts([part(new THREE.CylinderGeometry(0.12, 0.2, 6.6, 4, 1, true).translate(0, 3.3, 0), bark), clump([2.2, 1.0, 2.0], [0, 7.6, 0], crown, 9)]);
    return [addSway(mergeParts(parts), 3), simple, (mergeParts([part(new THREE.OctahedronGeometry(1).scale(2.2, 1.1, 2.0).translate(0, 7.4, 0), crown), part(new THREE.CylinderGeometry(0.1, 0.2, 6.6, 3, 1, true).translate(0, 3.3, 0), bark)]))];
  }
  if (kind === 'birch') {
    // A slim white trunk banded dark, a light open crown in tall lumps.
    const crown = shade(leaf, 1.22, 0.03);
    const parts = [limb(V(0, 0, 0), V(0.1, 5.6, 0), 0.14, 0.07, 6, T.birchBark)];
    for (let i = 0; i < 4; i++) parts.push(part(new THREE.CylinderGeometry(0.135 - i * 0.015, 0.14 - i * 0.015, 0.09, 6, 1, true).translate(0.02 * i, 0.7 + i * 1.05, 0), T.birchBand));
    for (const [x, y, z, r, s] of [[0, 6.1, 0, 1.3, 1], [0.8, 5.0, 0.3, 1.0, 2], [-0.7, 5.4, -0.3, 1.0, 3], [0.2, 7.2, 0.2, 0.9, 4], [-0.3, 4.4, 0.6, 0.8, 5]] as const) parts.push(clump([r, r * 1.45, r], [x, y, z], crown, s));
    const simple = mergeParts([part(new THREE.CylinderGeometry(0.07, 0.14, 4.5, 4, 1, true).translate(0, 2.25, 0), T.birchBark), clump([1.6, 2.4, 1.5], [0, 5.6, 0], crown, 9)]);
    return [addSway(mergeParts(parts), 2), simple, (mergeParts([part(new THREE.OctahedronGeometry(1).scale(1.5, 2.4, 1.5).translate(0, 5.6, 0), crown), part(new THREE.CylinderGeometry(0.06, 0.13, 4, 3, 1, true).translate(0, 2, 0), T.birchBark)]))];
  }
  if (kind === 'oak') {
    // A thick short trunk dividing into limbs, and a broad heavy crown.
    const crown = shade(leaf, 0.82, -0.01);
    const bark = shade(new THREE.Color(S.bark), 0.9);
    const parts = [limb(V(0, 0, 0), V(0, 2.6, 0), 0.5, 0.36, 7, bark), limb(V(0, 2.4, 0), V(1.6, 4.6, 0.4), 0.26, 0.14, 5, bark), limb(V(0, 2.4, 0), V(-1.4, 4.8, -0.5), 0.26, 0.14, 5, bark), limb(V(0, 2.5, 0), V(0.2, 5.4, -0.2), 0.24, 0.12, 5, bark)];
    for (const [x, y, z, r, s] of [[0, 5.8, 0, 2.3, 1], [2.0, 5.0, 0.6, 1.8, 2], [-1.9, 5.2, -0.6, 1.9, 3], [0.6, 6.3, -1.6, 1.6, 4], [-0.6, 5.6, 1.8, 1.7, 5], [1.2, 6.6, 1.0, 1.4, 6], [-1.0, 6.7, -1.1, 1.4, 7]] as const) parts.push(clump([r, r * 0.8, r], [x, y, z], crown, s));
    const simple = mergeParts([part(new THREE.CylinderGeometry(0.3, 0.45, 3.2, 4, 1, true).translate(0, 1.6, 0), bark), clump([3.6, 2.6, 3.4], [0, 5.6, 0], crown, 9)]);
    return [addSway(mergeParts(parts), 2.4), simple, (mergeParts([part(new THREE.OctahedronGeometry(1).scale(3.4, 2.4, 3.2).translate(0, 5.4, 0), crown), part(new THREE.CylinderGeometry(0.3, 0.45, 3, 3, 1, true).translate(0, 1.5, 0), bark)]))];
  }
  // Rowan: small, a rounded crown, and bunches of red berries.
  const crown = shade(leaf, 1.05, 0.01);
  const parts = [limb(V(0, 0, 0), V(0.1, 3.4, 0), 0.15, 0.09, 5, S.bark), limb(V(0.05, 2.4, 0), V(0.8, 3.8, 0.3), 0.07, 0.05, 4, S.bark)];
  for (const [x, y, z, r, s] of [[0, 4.4, 0, 1.4, 1], [0.9, 3.9, 0.4, 1.0, 2], [-0.8, 4.0, -0.3, 1.0, 3], [0.1, 5.1, -0.2, 0.9, 4]] as const) parts.push(clump([r, r * 0.9, r], [x, y, z], crown, s));
  for (const [x, y, z] of [[1.3, 3.8, 0.7], [-1.2, 4.0, -0.1], [0.4, 4.2, 1.3], [-0.3, 4.5, -1.3], [0.9, 4.9, -0.6], [-0.9, 3.6, 0.8]] as const) parts.push(part(new THREE.OctahedronGeometry(0.13).translate(x, y, z), T.berries));
  const simple = mergeParts([part(new THREE.CylinderGeometry(0.08, 0.15, 3, 4, 1, true).translate(0, 1.5, 0), S.bark), clump([1.9, 1.7, 1.8], [0, 4.4, 0], crown, 9)]);
  return [addSway(mergeParts(parts), 1.6), simple, (mergeParts([part(new THREE.OctahedronGeometry(1).scale(1.9, 1.6, 1.8).translate(0, 4.3, 0), crown)]))];
}

export class TreeField {
  readonly group = new THREE.Group();
  /** Each tree's copy matrix (16 numbers), worked out once. */
  private readonly mats: Float32Array;
  /** Each tree's kind (an index into KINDS) and where it stands. */
  private readonly kind: Uint8Array;
  private readonly at: Float32Array;
  /** Per kind: the three bands' copies (full, simple, far). */
  private readonly bands: THREE.InstancedMesh[][] = [];
  private last = new THREE.Vector3(1e9, 0, 1e9);
  private readonly t0 = performance.now();

  constructor() {
    const trees = REGION.trees;
    const n = trees.length;
    this.mats = new Float32Array(n * 16);
    this.kind = new Uint8Array(n);
    this.at = new Float32Array(n * 2);
    // Which kind each tree is: by the country's mix, from a hash of its place.
    const mix = KINDS.map((k) => Math.max(0, CONFIG.scenery.treeMix[k] ?? 0));
    const total = mix.reduce((a, b) => a + b, 0) || 1;
    const counts = new Array(KINDS.length).fill(0);
    const m = new THREE.Matrix4();
    const q = new THREE.Quaternion();
    const up = new THREE.Vector3(0, 1, 0);
    trees.forEach(([x, z, size], i) => {
      let u = hash(x, z, 5) * total;
      let k = 0;
      while (k < KINDS.length - 1 && u >= mix[k]) u -= mix[k++];
      while (mix[k] === 0 && k > 0) k--;
      this.kind[i] = k;
      counts[k]++;
      this.at[i * 2] = x;
      this.at[i * 2 + 1] = z;
      q.setFromAxisAngle(up, hash(x, z, 1) * Math.PI * 2);
      const tall = 0.9 + 0.2 * hash(x, z, 2);
      m.compose(new THREE.Vector3(x, groundHeight(x, z) - 0.15, z), q, new THREE.Vector3(size, size * tall, size));
      m.toArray(this.mats, i * 16);
    });
    const material = withSway(flatMaterial({ side: THREE.DoubleSide }));
    const plain = flatMaterial({ side: THREE.DoubleSide });
    const depth = withSway(new THREE.MeshDepthMaterial({ depthPacking: THREE.RGBADepthPacking, side: THREE.DoubleSide }));
    KINDS.forEach((kind, k) => {
      if (!counts[k]) {
        this.bands.push([]);
        return;
      }
      const geos = shapes(kind);
      const band = geos.map((g, b) => {
        // (Every band's copies sized for all of this kind, so a copy list is never replaced: the ink lines share it.)
        const mesh = new THREE.InstancedMesh(g, b === 0 ? material : plain, counts[k]);
        mesh.count = 0;
        mesh.frustumCulled = false;
        mesh.name = `trees ${kind} ${['near', 'mid', 'far'][b]}`;
        mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
        if (b === 0) mesh.customDepthMaterial = depth;
        else mesh.userData.noShadow = true;
        this.group.add(mesh);
        return mesh;
      });
      this.bands.push(band);
    });
  }

  /** Each frame: the wind's clock; and when you have moved far enough, each tree into its band. */
  update(eye: THREE.Vector3, swayTime: { value: number }): void {
    const C = CONFIG.trees;
    swayTime.value = (performance.now() - this.t0) / 1000;
    const dx = eye.x - this.last.x;
    const dz = eye.z - this.last.z;
    if (dx * dx + dz * dz < C.resort * C.resort) return;
    this.last.copy(eye);
    const near2 = C.near * C.near;
    const mid2 = CONFIG.terrain.treeRange * CONFIG.terrain.treeRange;
    const far2 = C.far * C.far;
    for (const band of this.bands) for (const mesh of band) mesh.count = 0;
    const n = this.kind.length;
    for (let i = 0; i < n; i++) {
      const x = this.at[i * 2] - eye.x;
      const z = this.at[i * 2 + 1] - eye.z;
      const d2 = x * x + z * z;
      if (d2 > far2) continue;
      const mesh = this.bands[this.kind[i]][d2 < near2 ? 0 : d2 < mid2 ? 1 : 2];
      (mesh.instanceMatrix.array as Float32Array).set(this.mats.subarray(i * 16, i * 16 + 16), mesh.count * 16);
      mesh.count++;
    }
    for (const band of this.bands) for (const mesh of band) mesh.instanceMatrix.needsUpdate = true;
  }
}
