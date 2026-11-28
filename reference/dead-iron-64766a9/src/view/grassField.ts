import * as THREE from 'three';
import { CONFIG } from '../config';
import { groundNormal, obstaclesNear, softnessAt, surfaceAt, type Obstacle } from '../sim/terrain';
import { waterDepth } from '../sim/water';
import { REGION } from '../world/region';
import type { RutMap } from './ruts';
import { len2 } from '../core/math';

/**
 * GRASS YOU WALK THROUGH (docs/PC_SCENERY_PLAN.md stage PC4; CONFIG.grass, `on` the PC tier's).
 *
 * Real blades round you, out to `range` m: a clump of `blades` tapered blades in every square
 * `cell` m a side of open ground (none on tracks, gravel, tarmac, water or steep rock; a share
 * of the squares left bare so it grows in patches), grass on dry ground and taller, darker rushes
 * on wet. Where each clump stands, its size, turn and colour come from a fixed rule from the
 * square's own place, so every player sees the same grass, and come back to the same grass.
 *
 * The clumps are worked out once for each `chunk` m square of ground as it comes in range, and
 * kept; the copy list is put together again when you have moved `step` m. Everything that changes
 * from moment to moment is done in the shader, for nothing:
 * - the clumps shrink away over the last of the range, so none pops in;
 * - the blades bend downwind, more at the tip, in gusts that run across the ground (the grass
 *   sheen's own wind, CONFIG.terrain.surfaceDetail.wind);
 * - where a wheel has pressed the ground (the rut picture the ground itself reads, view/ruts.ts)
 *   the blades lie down flat, so every wheel track, rut and torn patch shows in the grass.
 *
 * One draw call. The grass takes shadows but casts none, and has no ink lines. Drawing only:
 * nothing here is felt by a wheel or a foot.
 */
const G = () => CONFIG.grass;

/** A number from 0 to 1 made from a square's place and a salt: the same every time. */
function chance(cx: number, cz: number, salt: number): number {
  let h = (Math.imul(cx, 374761393) + Math.imul(cz, 668265263) + Math.imul(salt, 2147483647)) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}

/**
 * A clump, a metre tall in its own frame: `blades` blades round one foot, each a strip of three
 * triangles narrowing to its tip, curving out as it rises. Lit as the ground under it is (facing
 * up), its colour darker at the foot than the tip.
 */
function clumpShape(blades: number, width: number): THREE.BufferGeometry {
  const pos: number[] = [];
  const shade: number[] = [];
  const idx: number[] = [];
  for (let b = 0; b < blades; b++) {
    const a = (b / blades) * Math.PI * 2 + (b % 3) * 0.7;
    const [dx, dz] = [Math.cos(a), Math.sin(a)];
    const lean = 0.18 + 0.22 * ((b * 7) % 5) / 4;
    const tall = 0.65 + 0.35 * ((b * 3) % 4) / 3;
    const base = pos.length / 3;
    // Three heights up the blade: foot, middle, tip (the tip a single point).
    for (const [u, half] of [[0, width], [0.55, width * 0.65], [1, 0]] as const) {
      const out = lean * u * u + 0.04;
      const cx = dx * out;
      const cz = dz * out;
      const y = tall * u;
      if (half > 0) {
        pos.push(cx - dz * half, y, cz + dx * half, cx + dz * half, y, cz - dx * half);
        shade.push(u, u);
      } else {
        pos.push(cx, y, cz);
        shade.push(1);
      }
    }
    idx.push(base, base + 1, base + 2, base + 1, base + 3, base + 2, base + 2, base + 3, base + 4);
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.BufferAttribute(new Float32Array(pos), 3));
  g.setAttribute('normal', new THREE.BufferAttribute(new Float32Array(pos.length).map((_, i) => (i % 3 === 1 ? 1 : 0)), 3));
  // (The foot in the shade of the clump, the tips catching the light.)
  const rgb = new Float32Array(shade.length * 3);
  shade.forEach((u, i) => rgb.fill(0.62 + 0.45 * u, i * 3, i * 3 + 3));
  g.setAttribute('color', new THREE.BufferAttribute(rgb, 3));
  g.setIndex(idx);
  return g;
}

export class GrassField {
  readonly group = new THREE.Group();
  readonly on: boolean;
  private readonly mesh: THREE.InstancedMesh | null = null;
  /** Each worked-out square of ground: its clumps' copy matrices and colours. */
  private readonly chunks = new Map<string, { mats: Float32Array; cols: Float32Array; n: number }>();
  private readonly last = new THREE.Vector2(1e9, 1e9);
  private readonly eye = { value: new THREE.Vector3() };
  private readonly time = { value: 0 };
  private readonly t0 = performance.now();
  /** The ground's wheel-mark map (view/groundDetail.ts wayTexture: how far across a trail or track, and which), when there is one. */
  private ways: { data: Uint8Array; nx: number; nz: number } | null = null;

  /** Hands over the ground's wheel-mark map, so no grass grows in a trail's or track's wheel lines. */
  useWays(tex: THREE.DataTexture | null): void {
    this.ways = tex ? { data: tex.image.data as Uint8Array, nx: tex.image.width, nz: tex.image.height } : null;
  }

  /** Whether (x, z) is in the wheel lines of a trail or a track (the map's distance across, blended between its points). */
  private inMarks(x: number, z: number): boolean {
    const w = this.ways;
    if (!w) return false;
    const L = CONFIG.terrain.trackLines;
    const fc = (x + REGION.sizeX / 2) / REGION.cell;
    const fr = (z + REGION.sizeZ / 2) / REGION.cell;
    const c = Math.floor(fc);
    const r = Math.floor(fr);
    if (c < 0 || r < 0 || c >= w.nx - 1 || r >= w.nz - 1) return false;
    let side = 0;
    let weight = 0;
    let sort = 0;
    for (const [dc, dr, k] of [[0, 0, (1 - (fc - c)) * (1 - (fr - r))], [1, 0, (fc - c) * (1 - (fr - r))], [0, 1, (1 - (fc - c)) * (fr - r)], [1, 1, (fc - c) * (fr - r)]] as const) {
      const i = ((r + dr) * w.nx + c + dc) * 2;
      if (!w.data[i + 1]) continue;
      side += (w.data[i] - 128) * L.step * k;
      weight += k;
      sort = Math.max(sort, w.data[i + 1]);
    }
    if (weight < 0.5) return false;
    const d = Math.abs(side / weight);
    // (Each wheel line a little wider than drawn; and on a built track the whole of it is made ground anyway.)
    return Math.abs(d - L.gauge / 2) < L.mark / 2 + 0.15 || (sort === 120 && d < L.gauge / 2 + 0.6);
  }

  constructor(ruts: RutMap) {
    const C = G();
    this.group.name = 'grass';
    this.on = C.on && !CONFIG.terrain.snow.on && !REGION.bareSoft && !(typeof location !== 'undefined' && new URLSearchParams(location.search).get('grass') === 'off');
    if (!this.on) return;
    const R = CONFIG.ruts;
    const W = CONFIG.terrain.surfaceDetail.wind;
    const to = ((W.from + 180) * Math.PI) / 180;
    const f = (v: number): string => v.toFixed(5);
    const mat = new THREE.MeshLambertMaterial({ color: 0xffffff, vertexColors: true, side: THREE.DoubleSide });
    mat.onBeforeCompile = (shader) => {
      Object.assign(shader.uniforms, { grassEye: this.eye, grassTime: this.time, rutMap: { value: ruts.texture }, rutCentre: { value: ruts.centre } });
      shader.vertexShader = shader.vertexShader
        .replace(
          '#include <common>',
          `#include <common>
uniform vec3 grassEye;
uniform float grassTime;
uniform sampler2D rutMap;
uniform vec2 rutCentre;`,
        )
        .replace(
          '#include <begin_vertex>',
          `#include <begin_vertex>
#ifdef USE_INSTANCING
{
  vec2 foot = vec2( instanceMatrix[3][0], instanceMatrix[3][2] );
  // (Shrunk away over the last of the range.)
  float fade = clamp( ( ${f(C.range)} - distance( foot, grassEye.xz ) ) / ${f(C.range * 0.3)}, 0.0, 1.0 );
  // (Lying down where a wheel has pressed the ground: the ground's own rut picture.)
  vec2 off = abs( foot - rutCentre );
  float inWindow = 1.0 - smoothstep( ${f(R.span * 0.42)}, ${f(R.span * 0.48)}, max( off.x, off.y ) );
  float press = smoothstep( ${f(C.pressFrom)}, ${f(C.pressFull)}, texture2D( rutMap, foot / ${f(R.span)} ).r * inWindow );
  float u = position.y;
  // (The wind: gusts running across the ground, the tips bending most.)
  vec2 wind = vec2( ${f(Math.sin(to))}, ${f(-Math.cos(to))} );
  float gust = 0.55 + 0.45 * sin( dot( foot, wind ) * ${f((2 * Math.PI) / C.wind.across)} - grassTime * ${f(C.wind.speed)} );
  vec3 d = transpose( mat3( instanceMatrix ) ) * vec3( wind.x, 0.0, wind.y );
  vec2 dl = normalize( d.xz + 1e-5 );
  transformed.xz += dl * u * u * ${f(C.wind.amp)} * gust * ( 1.0 - press );
  // (Pressed: the blade laid over along its own lean, nearly flat.)
  vec2 laid = normalize( transformed.xz + 1e-5 );
  transformed.xz += laid * u * 0.6 * press;
  transformed.y *= 1.0 - ${f(C.flat)} * press;
  transformed *= fade;
}
#endif`,
        );
    };
    const mesh = new THREE.InstancedMesh(clumpShape(C.blades, C.width), mat, C.max);
    mesh.count = 0;
    mesh.frustumCulled = false;
    mesh.userData.noInk = true;
    mesh.name = 'grass';
    mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
    mesh.setColorAt(0, new THREE.Color(1, 1, 1));
    this.mesh = mesh;
    this.group.add(mesh);
  }

  /** The clumps of one `chunk` m square of ground, worked out the first time it is wanted. */
  private chunk(kx: number, kz: number, surface: (x: number, z: number) => number) {
    const key = `${kx},${kz}`;
    const had = this.chunks.get(key);
    if (had) return had;
    const C = G();
    const T = CONFIG.terrain.colours;
    const per = Math.round(C.chunk / C.cell);
    const mats = new Float32Array(per * per * 16);
    const cols = new Float32Array(per * per * 3);
    const m = new THREE.Matrix4();
    const q = new THREE.Quaternion();
    const up = new THREE.Vector3(0, 1, 0);
    const p = new THREE.Vector3();
    const s = new THREE.Vector3();
    const tint = new THREE.Color();
    const grass = new THREE.Color(T.grass);
    const dry = new THREE.Color(T.grassDry);
    const moor = new THREE.Color(T.moor);
    const nrm: [number, number, number] = [0, 1, 0];
    // (The trunks, rocks and posts in and round this square: no grass through them, and little under a tree's crown.)
    const near: Obstacle[] = obstaclesNear((kx + 0.5) * C.chunk, (kz + 0.5) * C.chunk, C.chunk * 0.75 + C.canopy);
    let n = 0;
    for (let j = 0; j < per; j++) {
      for (let i = 0; i < per; i++) {
        const cx = kx * per + i;
        const cz = kz * per + j;
        // (Patches: a share of squares left bare, more of them in broad drifts.)
        const patch = 0.5 + 0.5 * Math.sin(cx * C.cell * 0.13 + 1.1) * Math.cos(cz * C.cell * 0.11 - 0.4);
        if (chance(cx, cz, 11) < C.bare + 0.35 * patch * patch) continue;
        const x = (cx + chance(cx, cz, 12)) * C.cell;
        const z = (cz + chance(cx, cz, 13)) * C.cell;
        if (surfaceAt(x, z) !== 0 || waterDepth(x, z) > 0 || this.inMarks(x, z)) continue;
        let shaded = false;
        let blocked = false;
        for (const o of near) {
          const dd = len2(x - o.x, z - o.z);
          if (dd < o.r + 0.25) blocked = true;
          // (A trunk, not a rock: under its crown, where the needles and shade keep the grass down.)
          else if (o.r < 0.36 && dd < C.canopy * (o.r / 0.25)) shaded = true;
        }
        if (blocked || (shaded && chance(cx, cz, 17) > C.underTrees)) continue;
        groundNormal(x, z, nrm);
        if (nrm[1] < C.steepest) continue;
        const soft = softnessAt(x, z);
        const wet = soft > C.wetFrom;
        const vary = chance(cx, cz, 14);
        const [lo, hi] = wet ? C.rush : C.height;
        const tall = lo + (hi - lo) * vary * vary;
        const wide = tall * (wet ? 0.5 : 0.9);
        p.set(x, surface(x, z) - 0.02, z);
        q.setFromAxisAngle(up, chance(cx, cz, 15) * Math.PI * 2);
        s.set(wide, tall, wide);
        m.compose(p, q, s).toArray(mats, n * 16);
        // Its colour: the ground's grass, drier or greener patch by patch; rushes the moor's.
        if (wet) tint.copy(moor).multiplyScalar(0.8 + 0.25 * vary);
        else tint.copy(grass).lerp(dry, Math.min(1, patch * 0.8 + 0.4 * chance(cx, cz, 16))).multiplyScalar(0.85 + 0.25 * vary);
        cols.set([tint.r, tint.g, tint.b], n * 3);
        n++;
      }
    }
    const made = { mats, cols, n };
    this.chunks.set(key, made);
    return made;
  }

  /** Each frame: the wind's clock and where you are; and when you have moved far enough, the copy list put together again. */
  update(eye: THREE.Vector3, surface: (x: number, z: number) => number): void {
    if (!this.on || !this.mesh) return;
    const C = G();
    this.eye.value.copy(eye);
    this.time.value = (performance.now() - this.t0) / 1000;
    if (len2(eye.x - this.last.x, eye.z - this.last.y) < C.step) return;
    this.last.set(eye.x, eye.z);
    const mesh = this.mesh;
    const mats = mesh.instanceMatrix.array as Float32Array;
    const cols = mesh.instanceColor!.array as Float32Array;
    const k0x = Math.floor((eye.x - C.range) / C.chunk);
    const k1x = Math.floor((eye.x + C.range) / C.chunk);
    const k0z = Math.floor((eye.z - C.range) / C.chunk);
    const k1z = Math.floor((eye.z + C.range) / C.chunk);
    let n = 0;
    for (let kz = k0z; kz <= k1z; kz++) {
      for (let kx = k0x; kx <= k1x; kx++) {
        // (Squares wholly beyond the range are skipped.)
        const nx = Math.max(kx * C.chunk, Math.min(eye.x, (kx + 1) * C.chunk));
        const nz = Math.max(kz * C.chunk, Math.min(eye.z, (kz + 1) * C.chunk));
        if (len2(nx - eye.x, nz - eye.z) > C.range) continue;
        const c = this.chunk(kx, kz, surface);
        const take = Math.min(c.n, C.max - n);
        if (take <= 0) continue;
        mats.set(c.mats.subarray(0, take * 16), n * 16);
        cols.set(c.cols.subarray(0, take * 3), n * 3);
        n += take;
      }
    }
    mesh.count = n;
    mesh.instanceMatrix.needsUpdate = true;
    mesh.instanceColor!.needsUpdate = true;
    // (Squares well out of range are forgotten.)
    if (this.chunks.size > 600) {
      for (const key of this.chunks.keys()) {
        const [kx, kz] = key.split(',').map(Number);
        if (len2((kx + 0.5) * C.chunk - eye.x, (kz + 0.5) * C.chunk - eye.z) > C.range * 2) this.chunks.delete(key);
      }
    }
  }

  /** How many clumps are drawn now (for the checks). */
  get count(): number {
    return this.mesh?.count ?? 0;
  }
}
