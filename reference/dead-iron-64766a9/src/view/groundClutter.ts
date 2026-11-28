import * as THREE from 'three';
import { CONFIG } from '../config';
import { groundNormal, softnessAt, surfaceAt, surveyHeight as groundHeight } from '../sim/terrain';
import { waterDepth } from '../sim/water';
import { REGION } from '../world/region';
import { len2 } from '../core/math';

/**
 * THINGS STANDING ON THE GROUND NEAR YOU (docs/GROUND_LOOK_PLAN.md, stage G4; the owner:
 * "sparse"). Small low-poly pieces within `CONFIG.terrain.clutter.range` m of your eyes: tufts
 * of grass, taller rushes on wet ground, stones; in the snow country dead grass through the
 * snow and small clumps of snow. They slide past as you walk or drive, which is what makes the
 * ground read as ground and not as a painted sheet.
 *
 * Two instanced meshes (the blades, the lumps): two draw calls whatever the count. Where each
 * stands is worked out by a fixed rule from the ground itself (a point in every square of a
 * grid, kept or not by a number made from the square's own place), so it is the same every time
 * you come back and the same for every player; nothing is stored. The set is made again only
 * when you have moved `step` m. Each shrinks to nothing toward the edge of the range, so none
 * pops in. Drawn only: nothing here is felt by a wheel or a foot.
 */
const K = CONFIG.terrain.clutter;

/** A number from 0 to 1 made from a grid square's place and a salt: the same every time. */
function chance(cx: number, cz: number, salt: number): number {
  let h = (Math.imul(cx, 374761393) + Math.imul(cz, 668265263) + Math.imul(salt, 2147483647)) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}

/** A tuft: a few thin blades leaning out from one foot (its own frame: foot at the origin, a metre tall). */
function tuftShape(): THREE.BufferGeometry {
  const pts: number[] = [];
  const blades = 9;
  for (let i = 0; i < blades; i++) {
    const a = (i / blades) * Math.PI * 2 + (i % 2) * 0.4;
    // (An outer ring leaning well out, shorter; an inner one nearer upright, taller: a clump, not a star.)
    const inner = i % 3 === 0;
    const lean = inner ? 0.12 : 0.34 + 0.16 * (i % 2);
    const [dx, dz] = [Math.cos(a), Math.sin(a)];
    const half = inner ? 0.11 : 0.15;
    const tall = inner ? 1.0 : 0.62 + 0.2 * (i % 2);
    // (Its foot across the way it leans, its tip out along it.)
    pts.push(-dz * half, 0, dx * half, dz * half, 0, -dx * half, dx * lean, tall, dz * lean);
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.BufferAttribute(new Float32Array(pts), 3));
  // (Every blade is lit as the ground under it is, facing up: lit by its own tilt most would face away from the sun and go dark.)
  g.setAttribute('normal', new THREE.BufferAttribute(new Float32Array(pts.length).map((_, i) => (i % 3 === 1 ? 1 : 0)), 3));
  return g;
}

export class GroundClutter {
  readonly group = new THREE.Group();
  private readonly blades: THREE.InstancedMesh;
  private readonly lumps: THREE.InstancedMesh;
  private readonly at = new THREE.Vector2(1e9, 1e9);
  private readonly on: boolean;

  constructor() {
    this.group.name = 'groundClutter';
    this.on = K.on && !REGION.bareSoft && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('clutter') === 'off');
    // (Flat-sided, lit by the day's light as the ground is, seen from both sides: a blade has no back.)
    const mat = (flat: boolean): THREE.MeshLambertMaterial => new THREE.MeshLambertMaterial({ color: 0xffffff, flatShading: flat, side: THREE.DoubleSide });
    this.blades = new THREE.InstancedMesh(tuftShape(), mat(false), K.max[0]);
    this.lumps = new THREE.InstancedMesh(new THREE.IcosahedronGeometry(1, 0), mat(true), K.max[1]);
    for (const m of [this.blades, this.lumps]) {
      m.count = 0;
      m.frustumCulled = false;
      m.userData.noInk = true;
      // (Colours are set for each one.)
      m.setColorAt(0, new THREE.Color(1, 1, 1));
      this.group.add(m);
    }
  }

  /** Each frame: makes the set round the eye again if you have moved far enough. `surface`: the ground as it is now, ruts and all. */
  update(eye: THREE.Vector3, surface: (x: number, z: number) => number): void {
    if (!this.on || len2(eye.x - this.at.x, eye.z - this.at.y) < K.step) return;
    this.at.set(eye.x, eye.z);
    const C = CONFIG.terrain.colours;
    const snow = CONFIG.terrain.snow.on;
    const m = new THREE.Matrix4();
    const q = new THREE.Quaternion();
    const up = new THREE.Vector3(0, 1, 0);
    const pos = new THREE.Vector3();
    const size = new THREE.Vector3();
    const tint = new THREE.Color();
    const n: [number, number, number] = [0, 1, 0];
    let nb = 0;
    let nl = 0;
    const c0 = Math.floor((eye.x - K.range) / K.cell);
    const c1 = Math.ceil((eye.x + K.range) / K.cell);
    const r0 = Math.floor((eye.z - K.range) / K.cell);
    const r1 = Math.ceil((eye.z + K.range) / K.cell);
    for (let cz = r0; cz <= r1; cz++) {
      for (let cx = c0; cx <= c1; cx++) {
        // One point in each square, somewhere in it.
        const x = (cx + chance(cx, cz, 1)) * K.cell;
        const z = (cz + chance(cx, cz, 2)) * K.cell;
        const d = len2(x - eye.x, z - eye.z);
        if (d > K.range) continue;
        // (Smaller toward the edge of the range, so none pops in.)
        const fade = Math.min(1, (K.range - d) / (K.range * 0.3));
        const made = surfaceAt(x, z);
        const soft = softnessAt(x, z);
        const y = surface(x, z);
        // Not in water, not in a rut, not on tarmac, not on a cliff.
        if (made === 2 || waterDepth(x, z) > 0 || groundHeight(x, z) - y > 0.04) continue;
        groundNormal(x, z, n);
        if (n[1] < 0.8) continue;
        const pick = chance(cx, cz, 3);
        const vary = chance(cx, cz, 4);
        const turn = chance(cx, cz, 5) * Math.PI * 2;
        pos.set(x, y, z);
        q.setFromAxisAngle(up, turn);
        if (made === 0) {
          // Open ground: a tuft (a rush where it is wet; in snow the dead tips of what is under it), or now and then a stone (in snow a clump).
          const wet = soft > K.wetFrom && !snow;
          const share = snow ? K.tips : wet ? K.rushes : K.tufts;
          if (pick < share && nb < K.max[0]) {
            const tall = (wet ? K.rush : K.tuft)[0] + ((wet ? K.rush : K.tuft)[1] - (wet ? K.rush : K.tuft)[0]) * vary;
            const wide = tall * (wet ? 0.55 : 1.1) * (snow ? 0.8 : 1);
            size.set(wide * fade, tall * fade * (snow ? 0.7 : 1), wide * fade);
            this.blades.setMatrixAt(nb, m.compose(pos, q, size));
            tint.set(snow ? CONFIG.terrain.snow.tips : wet ? C.moor : vary > 0.5 ? C.grass : C.grassDry).multiplyScalar(snow ? 0.85 + 0.2 * vary : 0.72 + 0.3 * vary);
            this.blades.setColorAt(nb++, tint);
          } else if (pick > 1 - K.stones && nl < K.max[1]) {
            const big = K.stone[0] + (K.stone[1] - K.stone[0]) * vary * vary;
            size.set(big * fade, big * 0.55 * fade, big * (0.7 + 0.5 * chance(cx, cz, 6)) * fade);
            pos.y -= big * 0.12;
            this.lumps.setMatrixAt(nl, m.compose(pos, q, size));
            tint.set(snow ? C.grass : C.rock).multiplyScalar(snow ? 0.94 + 0.06 * vary : 0.8 + 0.4 * vary);
            this.lumps.setColorAt(nl++, tint);
          }
        } else if (pick < K.pebbles && nl < K.max[1] && !snow) {
          // Gravel and a track's earth: small stones lying on it.
          const big = K.pebble[0] + (K.pebble[1] - K.pebble[0]) * vary;
          size.set(big * fade, big * 0.5 * fade, big * fade);
          this.lumps.setMatrixAt(nl, m.compose(pos, q, size));
          tint.set(C.gravel).multiplyScalar(0.7 + 0.35 * vary);
          this.lumps.setColorAt(nl++, tint);
        }
      }
    }
    this.blades.count = nb;
    this.lumps.count = nl;
    for (const mesh of [this.blades, this.lumps]) {
      mesh.instanceMatrix.needsUpdate = true;
      if (mesh.instanceColor) mesh.instanceColor.needsUpdate = true;
    }
  }

  /** How many are drawn now (for the checks). */
  get counts(): [number, number] {
    return [this.blades.count, this.lumps.count];
  }
}
