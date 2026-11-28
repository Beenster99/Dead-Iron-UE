import * as THREE from 'three';
import { CONFIG } from '../config';
import { groundHeight } from '../sim/terrain';
import type { Working } from '../audio/toolAudio';
import { DAY } from './skyView';

/**
 * WHAT THE RESTORATION TOOLS THROW OFF (change set 271; owner, 27 Nov 2026: "there should be a
 * visual effect ... so you get feedback from what you're doing"), drawn only, each player's own:
 *   grinder  sparks off the disc's edge, white-yellow cooling to red, bouncing on the floor;
 *            on rust or paint, its dust too.
 *   brush    rust dust and flakes falling from under the bristles (a few grey motes on bare metal).
 *   spray    the can's mist from the nozzle to the panel, its colour, and the overspray where it lands.
 *   welder   the arc's blue-white glare flickering at the nozzle, spatter, and smoke rising.
 *   hammer   chips of rust or paint knocked off at each blow.
 *   filler   crumbs of filler off the spreader.
 * Three draw calls while anything is in the air (the glowing points, the dull ones, the arc), none
 * otherwise. Numbers: CONFIG.restore.fx.
 */

interface Bit {
  x: number;
  y: number;
  z: number;
  vx: number;
  vy: number;
  vz: number;
  age: number;
  life: number;
  /** Gravity (m/s²: negative rises), the air's drag (1/s). */
  fall: number;
  drag: number;
  r: number;
  g: number;
  b: number;
  a: number;
  /** A spark: cools from white-yellow to red as it ages. */
  hot: boolean;
}

/** A round soft dot, white, for the points' sprite. */
function dot(): THREE.Texture {
  const n = 32;
  const data = new Uint8Array(n * n * 4);
  for (let j = 0; j < n; j++)
    for (let i = 0; i < n; i++) {
      const d = Math.sqrt((i + 0.5 - n / 2) ** 2 + (j + 0.5 - n / 2) ** 2) / (n / 2);
      const a = Math.max(0, 1 - d) ** 1.5;
      data.set([255, 255, 255, Math.round(a * 255)], (j * n + i) * 4);
    }
  const t = new THREE.DataTexture(data, n, n);
  t.needsUpdate = true;
  return t;
}

class Pool {
  /** Every bit made once and kept (`n` of them in the air): nothing new is made while you work. */
  readonly bits: Bit[] = [];
  private n = 0;
  readonly points: THREE.Points;
  private readonly pos: Float32Array;
  private readonly col: Float32Array;

  constructor(
    readonly most: number,
    size: number,
    additive: boolean,
    map: THREE.Texture,
  ) {
    const geo = new THREE.BufferGeometry();
    this.pos = new Float32Array(most * 3);
    this.col = new Float32Array(most * 4);
    geo.setAttribute('position', new THREE.BufferAttribute(this.pos, 3).setUsage(THREE.DynamicDrawUsage));
    geo.setAttribute('color', new THREE.BufferAttribute(this.col, 4).setUsage(THREE.DynamicDrawUsage));
    geo.setDrawRange(0, 0);
    const mat = new THREE.PointsMaterial({ size, map, vertexColors: true, transparent: true, depthWrite: false, blending: additive ? THREE.AdditiveBlending : THREE.NormalBlending, sizeAttenuation: true });
    this.points = new THREE.Points(geo, mat);
    this.points.frustumCulled = false;
    this.points.visible = false;
    this.points.userData.noShadow = true;
  }

  /** A bit put in the air: the next kept one (the oldest's place taken when all are). */
  take(): Bit {
    if (this.n < this.bits.length) return this.bits[this.n++];
    if (this.bits.length < this.most) {
      const b = { x: 0, y: 0, z: 0, vx: 0, vy: 0, vz: 0, age: 0, life: 1, fall: 0, drag: 0, r: 1, g: 1, b: 1, a: 1, hot: false };
      this.bits.push(b);
      this.n++;
      return b;
    }
    return this.bits[Math.floor(Math.random() * this.most)];
  }

  step(dt: number, floor: number, light: number): void {
    let n = 0;
    for (let i = 0; i < this.n; i++) {
      const b = this.bits[i];
      b.age += dt;
      if (b.age >= b.life) continue;
      const k = Math.exp(-b.drag * dt);
      b.vx *= k;
      b.vz *= k;
      b.vy = b.vy * k - b.fall * dt;
      b.x += b.vx * dt;
      b.y += b.vy * dt;
      b.z += b.vz * dt;
      // (The floor: a spark bounces and skitters; dust settles.)
      if (b.y < floor) {
        b.y = floor;
        b.vy = b.hot ? -b.vy * 0.35 : 0;
        b.vx *= 0.5;
        b.vz *= 0.5;
      }
      // (The living kept in front, the spent behind them for reuse.)
      this.bits[i] = this.bits[n];
      this.bits[n++] = b;
    }
    this.n = n;
    for (let i = 0; i < n; i++) {
      const b = this.bits[i];
      const t = b.age / b.life;
      this.pos[i * 3] = b.x;
      this.pos[i * 3 + 1] = b.y;
      this.pos[i * 3 + 2] = b.z;
      if (b.hot) {
        // White-yellow, through orange, to a dull red as it cools (glowing: not dimmed by the dark).
        const heat = 1 - t;
        this.col[i * 4] = 1;
        this.col[i * 4 + 1] = Math.min(1, 0.25 + heat * 0.85);
        this.col[i * 4 + 2] = Math.max(0, heat - 0.55) * 1.6;
        this.col[i * 4 + 3] = heat;
      } else {
        this.col[i * 4] = b.r * light;
        this.col[i * 4 + 1] = b.g * light;
        this.col[i * 4 + 2] = b.b * light;
        this.col[i * 4 + 3] = b.a * (t < 0.15 ? t / 0.15 : 1 - (t - 0.15) / 0.85);
      }
    }
    const geo = this.points.geometry;
    geo.setDrawRange(0, n);
    (geo.getAttribute('position') as THREE.BufferAttribute).needsUpdate = true;
    (geo.getAttribute('color') as THREE.BufferAttribute).needsUpdate = true;
    this.points.visible = n > 0;
  }
}

const RUST = new THREE.Color(0x7a3e1c);
const GREY = new THREE.Color(0x8a8c88);
const FILLER = new THREE.Color(0x9ea08c);
const SMOKE = new THREE.Color(0x8c8c88);

export class WorkEffects {
  readonly group = new THREE.Group();
  private readonly sparks: Pool;
  private readonly dust: Pool;
  private readonly arc: THREE.Sprite;
  /** Emission owed (fractions of a bit carried from frame to frame), by stream. */
  private owed: Record<string, number> = {};
  private readonly side = new THREE.Vector3();
  private readonly up = new THREE.Vector3();
  private readonly vel = new THREE.Vector3();
  private readonly axis = new THREE.Vector3();
  private readonly back = new THREE.Vector3();
  private readonly toward = new THREE.Vector3();

  constructor() {
    const F = CONFIG.restore.fx;
    const map = dot();
    this.sparks = new Pool(F.most, F.sparkSize, true, map);
    this.dust = new Pool(F.most, F.dustSize, false, map);
    this.arc = new THREE.Sprite(new THREE.SpriteMaterial({ map, color: 0xd8ecff, blending: THREE.AdditiveBlending, depthWrite: false, transparent: true }));
    this.arc.visible = false;
    this.group.add(this.sparks.points, this.dust.points, this.arc);
    this.group.name = 'workEffects';
  }

  /** How many to make this frame of a stream at `rate` a second. */
  private count(key: string, rate: number, dt: number): number {
    const v = (this.owed[key] ?? 0) + rate * dt;
    const n = Math.floor(v);
    this.owed[key] = v - n;
    return n;
  }

  /** Puts a bit in the air from `pool` at `at` moving `v`, for `life` s; `c` null: a spark. */
  private bit(pool: Pool, at: THREE.Vector3, v: THREE.Vector3, life: number, fall: number, drag: number, c: THREE.Color | null, a = 1): void {
    const b = pool.take();
    b.x = at.x;
    b.y = at.y;
    b.z = at.z;
    b.vx = v.x;
    b.vy = v.y;
    b.vz = v.z;
    b.age = 0;
    b.life = life;
    b.fall = fall;
    b.drag = drag;
    b.r = c?.r ?? 1;
    b.g = c?.g ?? 1;
    b.b = c?.b ?? 1;
    b.a = a;
    b.hot = !c;
  }

  /** A random direction within a cone about `axis` (unit) of half-angle `spread` (rad), times `speed`. */
  private cone(axis: THREE.Vector3, spread: number, speed: number, out = this.vel): THREE.Vector3 {
    this.side.set(axis.y, axis.z, -axis.x).cross(axis).normalize();
    this.up.crossVectors(axis, this.side);
    const t = Math.random() * Math.PI * 2;
    const s = Math.sin(spread * Math.sqrt(Math.random()));
    return out
      .copy(axis)
      .multiplyScalar(Math.sqrt(1 - s * s))
      .addScaledVector(this.side, Math.cos(t) * s)
      .addScaledVector(this.up, Math.sin(t) * s)
      .multiplyScalar(speed);
  }

  /** Each frame: what is being worked (null: nothing; what is in the air still falls). */
  update(dt: number, w: Working | null, paint: THREE.Color | null): void {
    const F = CONFIG.restore.fx;
    const back = this.back;
    const axis = this.axis;
    const S = this.sparks;
    const D = this.dust;
    this.arc.visible = false;
    if (w) {
      back.copy(w.dir).negate();
      const coat = w.surface === 'coat' ? (paint ?? GREY) : RUST;
      const bite = w.biting ? 1 : 0.25;
      switch (w.kind) {
        case 'grinder': {
          // Sparks thrown off the disc's edge along its turning, mostly away from the work and down; dust where there is rust or paint to grind.
          axis.set(w.dir.z, 0, -w.dir.x).normalize().multiplyScalar(0.8).addScaledVector(back, 0.35);
          axis.y -= 0.25;
          axis.normalize();
          if (w.surface !== 'hole') for (let n = this.count('spark', F.grinder.sparks * bite, dt); n > 0; n--) this.bit(S, w.at, this.cone(axis, 0.45, F.grinder.speed * (0.6 + 0.6 * Math.random())), 0.25 + 0.5 * Math.random(), 9.8, 0.6, null);
          if (w.surface !== 'bare' && w.surface !== 'patch') for (let n = this.count('gdust', F.grinder.dust * bite, dt); n > 0; n--) this.bit(D, w.at, this.cone(axis, 0.8, 1 + Math.random()), 0.8 + 0.8 * Math.random(), 1.2, 2.5, coat, 0.55);
          break;
        }
        case 'brush': {
          const rate = w.surface === 'bare' || w.surface === 'patch' ? F.brush.bare : w.surface === 'thick' ? F.brush.thick : F.brush.dust;
          for (let n = this.count('bdust', rate * bite, dt); n > 0; n--) this.bit(D, w.at, this.cone(back, 1.1, 0.3 + 0.5 * Math.random()), 0.7 + 0.7 * Math.random(), 3.5, 2, w.surface === 'bare' ? GREY : coat, 0.7);
          break;
        }
        case 'primer':
        case 'paint': {
          // The mist from the nozzle to the panel, and the overspray puffing off it.
          const c = w.colour ?? GREY;
          const toward = this.toward.subVectors(w.at, w.from);
          const far = toward.length();
          axis.copy(toward).normalize();
          for (let n = this.count('mist', F.spray.mist, dt); n > 0; n--) this.bit(D, w.from, this.cone(axis, 0.16, (far / 0.18) * (0.8 + 0.4 * Math.random())), 0.18 + 0.1 * Math.random(), 0, 1.5, c, 0.32);
          for (let n = this.count('over', F.spray.over, dt); n > 0; n--) this.bit(D, w.at, this.cone(back, 1.2, 0.25 + 0.25 * Math.random()), 0.6 + 0.5 * Math.random(), -0.05, 2, c, 0.18);
          break;
        }
        case 'welder': {
          // The arc's glare, flickering; spatter; smoke.
          if (w.biting) {
            this.arc.visible = true;
            this.arc.position.copy(w.at).addScaledVector(back, 0.01);
            this.arc.scale.setScalar(F.welder.glare * (0.6 + 0.8 * Math.random()));
            for (let n = this.count('spatter', F.welder.spatter, dt); n > 0; n--) this.bit(S, w.at, this.cone(back, 1.2, 1 + 2.5 * Math.random()), 0.12 + 0.3 * Math.random(), 9.8, 1.5, null);
            axis.set(0, 1, 0);
            for (let n = this.count('smoke', F.welder.smoke, dt); n > 0; n--) this.bit(D, w.at, this.cone(axis, 0.5, 0.2 + 0.2 * Math.random()), 1.2 + Math.random(), -0.25, 1.2, SMOKE, 0.35);
          }
          break;
        }
        case 'hammer': {
          // Chips knocked off at each blow (the paint or rust there).
          if (w.strike) for (let n = 0; n < F.hammer.chips; n++) this.bit(D, w.at, this.cone(back, 1.0, 0.8 + 1.6 * Math.random()), 0.6 + 0.5 * Math.random(), 9.8, 0.8, w.surface === 'bare' ? GREY : coat, 0.9);
          break;
        }
        case 'patchKit': {
          for (let n = this.count('crumb', F.filler.crumbs * bite, dt); n > 0; n--) this.bit(D, w.at, this.cone(back, 1, 0.2 + 0.3 * Math.random()), 0.6, 6, 1, FILLER, 0.8);
          break;
        }
      }
    }
    const at = w?.at ?? this.lastAt;
    if (w) this.lastAt.copy(w.at);
    const floor = groundHeight(at.x, at.z) + 0.01;
    // (Dust is lit as the day is: it does not glow in the dark. Sparks do.)
    const light = 0.35 + 0.65 * DAY.value;
    this.sparks.step(dt, floor, light);
    this.dust.step(dt, floor, light);
  }
  private readonly lastAt = new THREE.Vector3();
}
