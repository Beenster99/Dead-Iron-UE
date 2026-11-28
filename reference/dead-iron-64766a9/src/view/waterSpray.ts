import * as THREE from 'three';
import { CONFIG } from '../config';
import { DAY, LIGHT } from './skyView';
import { CEL } from './celStyle';
import { MudSpray } from './mudSpray';
import { BILLOW_FRAG, BILLOW_VERT, puffTexture } from './exhaustSmoke';
import { WATER_SHADE, ripples, waterUniforms } from './waterShade';
import { groundHeight } from '../sim/terrain';
import { waterAt, type WaterHere } from '../sim/water';
import { len2 } from '../core/math';

/**
 * Water thrown up and pushed about by a truck in a burn, a tarn or the sea. Nothing here is
 * simulated for the game: where the water is, how deep, and how fast it runs are the model's
 * (sim/water.ts); how fast she is going through it and so how high her bow wave stands are the
 * model's too (sim/vehicle.ts reckons the same bow height for her engine's intake). This only
 * draws it.
 *
 * Two looks, a tier setting (CONFIG.splash.look):
 *   drops   the light tier's (the Quest's): white points, one draw call, as it always was.
 *   spray   the PC's (CONFIG.splash.pc):
 *     - DROPS: each a small lit streak drawn along its own motion on the screen (a drop seen in
 *       one frame is a short line), glinting where the sun catches it; many more and smaller.
 *       A drop that falls back onto water leaves a ripple ring; onto the ground it is gone.
 *     - MIST: fine spray thrown with the drops and off a breaking bow wave: lit, fraying puffs,
 *       drawn as the PC's exhaust smoke is (view/exhaustSmoke.ts), sorted far to near.
 *     - FOAM: patches lying on the water that spread, drift downstream with the current and
 *       break up into lace as they age, and ripple rings; thrown where a wheel churns, down her
 *       sides and behind her as she goes (her wake), and lapping round her standing still.
 *     - THE BOW WAVE: a sheet of water heaped up against her leading end (her front going
 *       forward, her tail backing), as high as the model says, falling away to a crest that
 *       breaks white and runs back down her sides as the two arms of a V, spreading at the
 *       Kelvin angle. Lit by the same rule as the PC's burns (view/waterShade.ts).
 *   Four draw calls (and one more for each bow wave), none of them when nothing is in the water.
 */
const P = CONFIG.splash.pc;

/** What a truck in (or near) the water is doing, for her bow wave and wake (App.markGround). */
export interface HullInWater {
  /** The middle of her front and of her tail, at her rub height (world). */
  front: THREE.Vector3;
  rear: THREE.Vector3;
  /** Half her width (m). */
  half: number;
  /** Her velocity (world, m/s). */
  vel: THREE.Vector3;
  /** The bow wave's height per (m/s)^2, CONFIG.truck.water.bow (her kind's). */
  bow: number;
}

interface Wave {
  id: string;
  mesh: THREE.Mesh;
  /** Its height now (m), eased toward the model's. */
  h: number;
  /** Which end leads: 1 her front, -1 her tail. */
  lead: number;
  seen: boolean;
}

export class WaterSpray {
  /** What is put in the scene. */
  readonly object: THREE.Group = new THREE.Group();
  private readonly pc: boolean;
  /** Whether this is the PC's lit water, which alone draws a hull's bow wave (`hull`). */
  get lit(): boolean {
    return this.pc;
  }
  /** The light tier's drops. */
  private readonly dots: MudSpray | null = null;
  private clock = 0;
  private frame = 0;
  private readonly here: WaterHere = { surface: 0, depth: 0, current: [0, 0] };

  // ---- drops ----
  private readonly nD: number;
  private readonly dPos: Float32Array;
  private readonly dVel: Float32Array;
  private readonly dLife: Float32Array;
  private readonly dSize: Float32Array;
  private readonly drawD: { pos: Float32Array; vel: Float32Array; mesh: THREE.Mesh } | null = null;
  private nextD = 0;
  private owedD = 0;

  // ---- mist ----
  private readonly nM: number;
  private readonly mPos: Float32Array;
  private readonly mVel: Float32Array;
  private readonly mAge: Float32Array;
  private readonly mLife: Float32Array;
  private readonly mSeed: Float32Array;
  private readonly mSpin: Float32Array;
  private readonly mStrength: Float32Array;
  private readonly mDist: Float32Array;
  private readonly mOrder: number[] = [];
  private readonly drawM: { pos: Float32Array; look: Float32Array; turn: Float32Array; mesh: THREE.Mesh; uniforms: Record<string, THREE.IUniform> } | null = null;
  private nextM = 0;
  private owedM = 0;

  // ---- foam and rings ----
  private readonly nF: number;
  /** x, y, z; drift x, z; the current x, z (where it was laid). */
  private readonly fPos: Float32Array;
  private readonly fVel: Float32Array;
  private readonly fAge: Float32Array;
  private readonly fLife: Float32Array;
  /** start size, end size, ring (1) or foam (0), a random number. */
  private readonly fShape: Float32Array;
  private readonly fStrength: Float32Array;
  private readonly drawF: { pos: Float32Array; shape: Float32Array; look: Float32Array; mesh: THREE.Mesh } | null = null;
  private nextF = 0;

  // ---- bow waves ----
  private readonly waves: Wave[] = [];
  private readonly waveMaterial: THREE.ShaderMaterial | null = null;
  private readonly time = { value: 0 };

  constructor() {
    this.object.name = 'waterSpray';
    this.pc = CONFIG.splash.look === 'spray';
    const SP = CONFIG.splash;
    if (!this.pc) {
      this.dots = new MudSpray(SP.colour, SP.size, SP.count, 'splash');
      this.object.add(this.dots.points);
    }
    this.nD = this.pc ? SP.count : 0;
    this.dPos = new Float32Array(this.nD * 3).fill(-9999);
    this.dVel = new Float32Array(this.nD * 3);
    this.dLife = new Float32Array(this.nD);
    this.dSize = new Float32Array(this.nD);
    this.nM = this.pc ? P.mist.count : 0;
    this.mPos = new Float32Array(this.nM * 3);
    this.mVel = new Float32Array(this.nM * 3);
    this.mAge = new Float32Array(this.nM);
    this.mLife = new Float32Array(this.nM);
    this.mSeed = new Float32Array(this.nM);
    this.mSpin = new Float32Array(this.nM);
    this.mStrength = new Float32Array(this.nM);
    this.mDist = new Float32Array(this.nM);
    this.nF = this.pc ? P.foam.count : 0;
    this.fPos = new Float32Array(this.nF * 3);
    this.fVel = new Float32Array(this.nF * 4);
    this.fAge = new Float32Array(this.nF);
    this.fLife = new Float32Array(this.nF);
    this.fShape = new Float32Array(this.nF * 4);
    this.fStrength = new Float32Array(this.nF);
    if (!this.pc) return;

    const quad = new THREE.PlaneGeometry(1, 1);
    const instanced = (attrs: Record<string, [Float32Array, number]>): THREE.InstancedBufferGeometry => {
      const geo = new THREE.InstancedBufferGeometry();
      geo.index = quad.index;
      geo.setAttribute('position', quad.attributes.position);
      geo.setAttribute('uv', quad.attributes.uv);
      for (const [name, [arr, size]] of Object.entries(attrs)) geo.setAttribute(name, new THREE.InstancedBufferAttribute(arr, size).setUsage(THREE.DynamicDrawUsage));
      geo.instanceCount = 0;
      return geo;
    };
    const light = {
      ...THREE.UniformsUtils.clone(THREE.UniformsLib.fog),
      uDay: DAY,
      uSunDir: LIGHT.dir,
      uSun: LIGHT.sun,
      uSky: LIGHT.sky,
      uGround: LIGHT.ground,
    };

    // Drops.
    {
      const pos = new Float32Array(this.nD * 3);
      const vel = new Float32Array(this.nD * 4);
      const mat = new THREE.ShaderMaterial({ transparent: true, depthWrite: false, fog: true, uniforms: { ...light, uStreak: { value: P.drops.streak }, uOpacity: { value: P.drops.opacity } }, vertexShader: DROP_VERT, fragmentShader: DROP_FRAG });
      const mesh = new THREE.Mesh(instanced({ iPos: [pos, 3], iVel: [vel, 4] }), mat);
      mesh.frustumCulled = false;
      mesh.renderOrder = 3;
      mesh.name = 'splashDrops';
      this.drawD = { pos, vel, mesh };
      this.object.add(mesh);
    }
    // Mist: the smoke's billows, white.
    {
      const pos = new Float32Array(this.nM * 3);
      const look = new Float32Array(this.nM * 4);
      const turn = new Float32Array(this.nM * 2);
      const uniforms = { ...light, uMap: { value: puffTexture(CONFIG.smoke.billows.texture) }, uTime: { value: 0 }, uOpacity: { value: P.mist.opacity }, uErode: { value: 1.1 }, uBands: { value: CEL ? CONFIG.cel.bands + 1 : 0 } };
      const mat = new THREE.ShaderMaterial({ transparent: true, depthWrite: false, fog: true, uniforms, vertexShader: BILLOW_VERT, fragmentShader: BILLOW_FRAG });
      const mesh = new THREE.Mesh(instanced({ iPos: [pos, 3], iLook: [look, 4], iTurn: [turn, 2] }), mat);
      mesh.frustumCulled = false;
      mesh.renderOrder = 5;
      mesh.name = 'splashMist';
      this.drawM = { pos, look, turn, mesh, uniforms };
      this.object.add(mesh);
    }
    // Foam and rings, lying flat on the water.
    {
      const pos = new Float32Array(this.nF * 3);
      const shape = new Float32Array(this.nF * 4);
      const look = new Float32Array(this.nF * 2);
      const mat = new THREE.ShaderMaterial({
        transparent: true,
        depthWrite: false,
        fog: true,
        polygonOffset: true,
        polygonOffsetFactor: -2,
        polygonOffsetUnits: -4,
        uniforms: { ...light, uLace: { value: ripples() }, uBands: { value: CEL ? CONFIG.cel.bands + 1 : 0 } },
        vertexShader: FOAM_VERT,
        fragmentShader: FOAM_FRAG,
      });
      const mesh = new THREE.Mesh(instanced({ iPos: [pos, 3], iShape: [shape, 4], iLook: [look, 2] }), mat);
      mesh.frustumCulled = false;
      mesh.renderOrder = 2;
      mesh.name = 'splashFoam';
      this.drawF = { pos, shape, look, mesh };
      this.object.add(mesh);
    }
    // The bow waves' one material.
    this.waveMaterial = new THREE.ShaderMaterial({
      transparent: true,
      depthWrite: false,
      fog: true,
      side: THREE.DoubleSide,
      uniforms: { ...waterUniforms(), uWater: { value: new THREE.Color(CONFIG.scenery.water) }, uLace: { value: ripples() }, uTime: this.time },
      vertexShader: WAVE_VERT,
      fragmentShader: WAVE_FRAG,
    });
  }

  /**
   * Throws `n` drops (n may be fractional: the rest is owed to the next call) from about `at`
   * (on the water's surface; scattered `scatter` m), each at about `vel` with `jitter` m/s of
   * randomness, living about `life` s. On the PC, with them some mist and foam where they leave.
   */
  burst(at: THREE.Vector3, vel: THREE.Vector3, jitter: number, scatter: number, n: number, life: number): void {
    if (this.dots) return this.dots.burst(at, vel, jitter, scatter, n, life);
    const r = () => Math.random() * 2 - 1;
    this.owedD += n * P.drops.more;
    while (this.owedD >= 1) {
      this.owedD -= 1;
      const i = this.nextD;
      this.nextD = (this.nextD + 1) % this.nD;
      // (Small drops are many and fast; a few big ones are thrown slower.)
      const big = Math.random() ** 3;
      const sp = 1.15 - 0.4 * big;
      this.dPos.set([at.x + r() * scatter, at.y + Math.random() * 0.08, at.z + r() * scatter], i * 3);
      this.dVel.set([(vel.x + r() * jitter) * sp, vel.y * (0.55 + 0.7 * Math.random()) * sp, (vel.z + r() * jitter) * sp], i * 3);
      this.dLife[i] = life * (0.7 + 0.6 * Math.random());
      this.dSize[i] = P.drops.size[0] + (P.drops.size[1] - P.drops.size[0]) * big;
    }
    // Mist with them, the thicker the more there are.
    this.owedM += n * P.mist.share;
    while (this.owedM >= 1) {
      this.owedM -= 1;
      this.mist(at, vel, scatter, 0.6 + 0.4 * Math.random());
    }
    // Foam where they leave the water.
    if (Math.random() < n * P.foam.perDrop) this.foam(at.x + r() * scatter, at.y, at.z + r() * scatter, vel.x * 0.1, vel.z * 0.1, false, 0.6 + 0.4 * Math.random());
  }

  /** A puff of mist at `at`, going about `vel`. */
  private mist(at: THREE.Vector3, vel: THREE.Vector3, scatter: number, strength: number): void {
    const i = this.nextM;
    this.nextM = (this.nextM + 1) % this.nM;
    const r = () => Math.random() * 2 - 1;
    this.mPos.set([at.x + r() * scatter, at.y + 0.1 + Math.random() * 0.2, at.z + r() * scatter], i * 3);
    this.mVel.set([vel.x * 0.5 + r() * 0.3, vel.y * 0.35 + P.mist.rise, vel.z * 0.5 + r() * 0.3], i * 3);
    this.mAge[i] = 0;
    this.mLife[i] = P.mist.life * (0.7 + 0.6 * Math.random());
    this.mSeed[i] = Math.random();
    this.mSpin[i] = Math.random() * Math.PI * 2;
    this.mStrength[i] = strength;
  }

  /** A patch of foam (or a ring) on the water at (x, y, z), drifting at (vx, vz) besides the current there. */
  private foam(x: number, y: number, z: number, vx: number, vz: number, ring: boolean, strength: number, size = 1): void {
    const w = waterAt(x, z, this.here);
    if (!w) return;
    const i = this.nextF;
    this.nextF = (this.nextF + 1) % this.nF;
    const F = P.foam;
    this.fPos.set([x, w.surface, z], i * 3);
    this.fVel.set([vx, vz, w.current[0], w.current[1]], i * 4);
    this.fAge[i] = 0;
    this.fLife[i] = (ring ? F.ringLife : F.life) * (0.7 + 0.6 * Math.random());
    const s0 = ring ? 0.06 * size : F.size[0] * size * (0.7 + 0.6 * Math.random());
    const s1 = ring ? F.ringSize * size * (0.7 + 0.6 * Math.random()) : F.size[1] * size * (0.7 + 0.6 * Math.random());
    this.fShape.set([s0, s1, ring ? 1 : 0, Math.random()], i * 4);
    this.fStrength[i] = strength;
    void y;
  }

  /**
   * A truck in or near water, each frame (PC only): her bow wave, her wake, and the water
   * lapping round her. `id` keeps her wave hers from frame to frame.
   */
  hull(id: string, h: HullInWater, dt: number): void {
    if (!this.pc || dt <= 0) return;
    const fwd = new THREE.Vector3().subVectors(h.front, h.rear).setY(0);
    const length = fwd.length();
    if (length < 0.5) return;
    fwd.divideScalar(length);
    const right = new THREE.Vector3(-fwd.z, 0, fwd.x);
    const mid = new THREE.Vector3().addVectors(h.front, h.rear).multiplyScalar(0.5);
    // (Quick look first: most of the time she is nowhere near water.)
    const wMid = waterAt(mid.x, mid.z, this.here);
    const wetMid = wMid ? { surface: wMid.surface, depth: wMid.depth, cx: wMid.current[0], cz: wMid.current[1] } : null;
    let wave = this.waves.find((w) => w.id === id) ?? null;
    if (!wetMid && !waterAt(h.front.x, h.front.z, this.here) && !waterAt(h.rear.x, h.rear.z, this.here)) {
      if (wave) wave.seen = true;
      if (wave) wave.h = Math.max(0, wave.h - dt * 2);
      return;
    }
    // Her speed through the water (the current's taken off), and which end of her leads.
    const cx = wetMid?.cx ?? 0;
    const cz = wetMid?.cz ?? 0;
    const vx = h.vel.x - cx;
    const vz = h.vel.z - cz;
    const along = vx * fwd.x + vz * fwd.z;
    const v = len2(vx, vz);
    const lead = along >= 0 ? 1 : -1;
    const end = lead > 0 ? h.front : h.rear;
    const wEnd = waterAt(end.x, end.z, this.here);
    // The bow wave: the model's own height (sim/vehicle.ts), smaller in shallow water, only while her end is in it.
    const B = P.bow;
    let target = 0;
    if (wEnd && wEnd.depth > 0.08) target = Math.min(B.most, h.bow * along * along * Math.min(1, wEnd.depth / 0.4));
    if (!wave && target > 0.02) wave = this.takeWave(id);
    if (wave) {
      wave.seen = true;
      if (wave.h < 0.01) wave.lead = lead;
      // (Turning round from forward to back: the old one sinks first.)
      const want = wave.lead === lead ? target : 0;
      wave.h += (want - wave.h) * Math.min(1, dt / B.ease);
      if (wave.h > 0.005 && wEnd) this.shapeWave(wave, wave.lead > 0 ? h.front : h.rear, fwd.clone().multiplyScalar(wave.lead), h.half, length, wEnd.surface, Math.abs(along));
      else wave.mesh.visible = false;
    }
    const r = () => Math.random() * 2 - 1;
    const W = P.wake;
    const surface = wetMid?.surface ?? wEnd?.surface ?? null;
    if (surface === null) return;
    // Foam down her sides as she goes, pushed out a little: the wake.
    for (const side of [-1, 1]) {
      let n = W.side * v * dt;
      while (n > 0) {
        if (n < 1 && Math.random() > n) break;
        n -= 1;
        const u = Math.random();
        const at = h.rear.clone().lerp(h.front, lead > 0 ? 1 - u * 0.9 : u * 0.9).addScaledVector(right, side * (h.half + 0.08 + Math.random() * 0.15));
        this.foam(at.x, surface, at.z, right.x * side * 0.25 * v * B.spread, right.z * side * 0.25 * v * B.spread, false, 0.5 + 0.4 * Math.min(1, v / 2));
      }
    }
    // Churned water behind her: foam in her track.
    {
      let n = W.stern * v * dt;
      const tail = lead > 0 ? h.rear : h.front;
      while (n > 0) {
        if (n < 1 && Math.random() > n) break;
        n -= 1;
        const at = tail.clone().addScaledVector(fwd, -lead * (0.2 + Math.random() * 0.6)).addScaledVector(right, r() * h.half * 0.9);
        this.foam(at.x, surface, at.z, r() * 0.2, r() * 0.2, false, 0.45 + 0.4 * Math.min(1, v / 2), 1.2);
      }
    }
    // Standing in it (or creeping): the water laps at her, little rings off her sides.
    if (v < 0.8 && Math.random() < W.lap * dt * (1 - v / 0.8) * 2) {
      const side = Math.random() < 0.5 ? -1 : 1;
      const at = h.rear.clone().lerp(h.front, Math.random()).addScaledVector(right, side * (h.half + 0.05));
      this.foam(at.x, surface, at.z, 0, 0, true, 0.5, 1.4);
    }
    // A wave breaking at her end throws spray and mist forward and up.
    if (wave && wave.h > B.foamFrom && wEnd) {
      const out = fwd.clone().multiplyScalar(wave.lead);
      const k = (wave.h - B.foamFrom) * Math.abs(along);
      const at = end.clone().addScaledVector(out, 0.25 + 0.2 * wave.h).setY(wEnd.surface + wave.h * 0.8);
      const vel = out.clone().multiplyScalar(0.8 * Math.abs(along)).setY(1 + 2.5 * wave.h);
      for (let s = -1; s <= 1; s += 2) {
        const a = at.clone().addScaledVector(right, s * h.half * 0.7);
        const vv = vel.clone().addScaledVector(right, s * 0.9 * Math.abs(along) * B.spread * 2);
        this.burstQuiet(a, vv, 0.6, h.half * 0.4, 30 * k * dt, 0.8);
      }
      if (wave.h > B.mistFrom && Math.random() < (wave.h - B.mistFrom) * Math.abs(along) * dt * 3) this.mist(at, vel, h.half * 0.6, 0.7);
      // Its white crest is left behind it on the water.
      let n = 6 * k * dt;
      while (n > 0) {
        if (n < 1 && Math.random() > n) break;
        n -= 1;
        const s = Math.random() < 0.5 ? -1 : 1;
        const a = end.clone().addScaledVector(out, 0.3 + 0.3 * Math.random()).addScaledVector(right, s * (h.half * Math.random() + 0.3));
        this.foam(a.x, surface, a.z, right.x * s * 0.4 * v * B.spread, right.z * s * 0.4 * v * B.spread, false, 0.8);
      }
    }
  }

  /** Drops alone (no mist or foam of their own): the bow wave's spray. */
  private burstQuiet(at: THREE.Vector3, vel: THREE.Vector3, jitter: number, scatter: number, n: number, life: number): void {
    const m = this.owedM;
    this.burst(at, vel, jitter, scatter, n / P.drops.more, life);
    this.owedM = m;
  }

  private takeWave(id: string): Wave | null {
    let w = this.waves.find((x) => !x.seen && x.h < 0.01 && x.id !== id) ?? this.waves.find((x) => x.h < 0.005);
    if (!w) {
      if (this.waves.length >= P.bow.waves || !this.waveMaterial) return null;
      const [nu, nr] = P.bow.grid;
      const geo = new THREE.BufferGeometry();
      geo.setAttribute('position', new THREE.BufferAttribute(new Float32Array(nu * nr * 3), 3).setUsage(THREE.DynamicDrawUsage));
      geo.setAttribute('normal', new THREE.BufferAttribute(new Float32Array(nu * nr * 3), 3).setUsage(THREE.DynamicDrawUsage));
      geo.setAttribute('wave', new THREE.BufferAttribute(new Float32Array(nu * nr * 3), 3).setUsage(THREE.DynamicDrawUsage));
      const idx: number[] = [];
      for (let i = 0; i < nu - 1; i++) for (let j = 0; j < nr - 1; j++) {
        const a = i * nr + j;
        idx.push(a, a + nr, a + 1, a + 1, a + nr, a + nr + 1);
      }
      geo.setIndex(idx);
      const mesh = new THREE.Mesh(geo, this.waveMaterial);
      mesh.frustumCulled = false;
      mesh.renderOrder = 2;
      mesh.name = 'bowWave';
      this.object.add(mesh);
      w = { id, mesh, h: 0, lead: 1, seen: true };
      this.waves.push(w);
    }
    w.id = id;
    w.h = 0;
    w.seen = true;
    return w;
  }

  /**
   * The bow wave's sheet, `h` m high, against the end at `end` (going along `out`, unit,
   * horizontal), `half` her half width, `length` her length, on water at `surface`, she
   * going `v` m/s through it. Round her end and back down both sides: along the sheet `u`
   * from -1 (her left side, back) through 0 (the middle of her end) to 1; out from her `r`.
   */
  private shapeWave(w: Wave, end: THREE.Vector3, out: THREE.Vector3, half: number, length: number, surface: number, v: number): void {
    const B = P.bow;
    const [nu, nr] = B.grid;
    const right = new THREE.Vector3(-out.z, 0, out.x);
    const pos = w.mesh.geometry.attributes.position as THREE.BufferAttribute;
    const look = w.mesh.geometry.attributes.wave as THREE.BufferAttribute;
    const H = w.h;
    // The water piled against a flat end stands off it a little, rounded at her corners.
    const bulge = 0.12 + 0.25 * H;
    const back = B.back * length;
    // (The path round her: side, corner, end, corner, side; by distance along it.)
    const arc = (Math.PI / 2) * (half + bulge) * 0.5;
    const total = back + arc;
    const t = this.clock;
    const at = new THREE.Vector3();
    const n = new THREE.Vector3();
    for (let i = 0; i < nu; i++) {
      const u = (i / (nu - 1)) * 2 - 1;
      const s = Math.sign(u) || 1;
      const p = Math.abs(u) * total;
      // Where on her outline, and the way out from it.
      let b = 0;
      if (p <= arc) {
        const phi = (p / arc) * (Math.PI / 2);
        at.copy(end).addScaledVector(out, bulge * Math.cos(phi)).addScaledVector(right, s * half * Math.sin(phi));
        n.copy(out).multiplyScalar(Math.cos(phi) / bulge).addScaledVector(right, (s * Math.sin(phi)) / half).normalize();
      } else {
        b = p - arc;
        at.copy(end).addScaledVector(out, -b).addScaledVector(right, s * half);
        n.copy(right).multiplyScalar(s);
      }
      // Down her sides the wave is lower and its crest farther out, at the Kelvin angle.
      const fade = Math.exp(-b / (0.45 * back + 0.01)) * (1 - Math.pow(b / back, 3));
      const crest = 0.15 + 0.25 * H + b * B.spread;
      const width = 0.35 + 0.5 * H + 0.08 * v;
      const reach = crest + 2.6 * width;
      // (A slow wobble along the crest, so it lives.)
      const wob = 1 + 0.08 * Math.sin(u * 9 + t * 5.3) + 0.05 * Math.sin(u * 23 - t * 8.1);
      for (let j = 0; j < nr; j++) {
        const r = j / (nr - 1);
        // (Points closer together near her, where the water is steepest.)
        const d = reach * r * r;
        // Heaped against her face, a crest out from it, a small trough beyond, back to level.
        const heap = Math.exp(-((d / (crest + 0.3 * width)) ** 2));
        const hump = Math.exp(-(((d - crest) / width) ** 2));
        const trough = Math.exp(-(((d - crest - 1.6 * width) / (0.7 * width)) ** 2));
        const y = H * fade * wob * (0.55 * heap + 0.6 * hump - 0.14 * trough);
        const k = (i * nr + j) * 3;
        // (Its inner edge a little inside her, so no gap shows at her side.)
        const x = at.x + n.x * (d - 0.04);
        const z = at.z + n.z * (d - 0.04);
        pos.array[k] = x;
        pos.array[k + 1] = surface + y + 0.01;
        pos.array[k + 2] = z;
        // look: out share, foam (the breaking crest and the white against her), how much shows.
        // (Where it breaks: a narrow white line along the crest, broken into streaks along it,
        // and the water churned white hard against her; little on its smooth outer flank.)
        const breaking = Math.min(1, Math.max(0, (H * fade - B.foamFrom * 0.5) / (B.foamFrom * 2)));
        const crestLine = Math.exp(-(((d - crest) / (0.45 * width)) ** 2));
        const streak = 0.65 + 0.35 * Math.sin(u * 17 + 2.3 * Math.sin(u * 5 + t * 0.7));
        const foam = breaking * (0.95 * crestLine * streak + 0.9 * heap ** 4) + 0.3 * Math.min(1, v / 2) * heap ** 3 * fade;
        const edge = Math.min(1, (1 - r) / 0.35) * Math.min(1, (1 - Math.abs(u)) / 0.2);
        // (None over dry ground: past the bank.)
        const g = groundHeight(x, z);
        look.array[k] = r;
        look.array[k + 1] = Math.min(1, foam);
        look.array[k + 2] = edge * (g > surface + y ? 0 : 1);
      }
    }
    pos.needsUpdate = true;
    look.needsUpdate = true;
    w.mesh.geometry.computeVertexNormals();
    w.mesh.visible = true;
  }

  /** Each frame, after every truck's `burst` and `hull`: moves and draws it all; `eye`, the camera's place (the mist is sorted from it). */
  update(dt: number, eye: THREE.Vector3): void {
    if (this.dots) return this.dots.update(dt);
    this.clock += dt;
    this.time.value = this.clock;
    this.frame++;
    for (const w of this.waves) {
      if (!w.seen) w.h = Math.max(0, w.h - dt * 2);
      if (w.h < 0.005) w.mesh.visible = false;
      w.seen = false;
    }
    this.stepDrops(dt);
    this.stepMist(dt, eye);
    this.stepFoam(dt);
  }

  private stepDrops(dt: number): void {
    const D = this.drawD!;
    let live = 0;
    const drag = Math.exp(-0.25 * dt);
    for (let i = 0; i < this.nD; i++) {
      if (this.dLife[i] <= 0) continue;
      this.dLife[i] -= dt;
      const k = i * 3;
      if (this.dLife[i] <= 0) continue;
      this.dVel[k] *= drag;
      this.dVel[k + 2] *= drag;
      this.dVel[k + 1] -= 9.81 * dt;
      this.dPos[k] += this.dVel[k] * dt;
      this.dPos[k + 1] += this.dVel[k + 1] * dt;
      this.dPos[k + 2] += this.dVel[k + 2] * dt;
      // Falling back: onto water, a ring (the bigger drops); onto the ground, gone.
      if (this.dVel[k + 1] < 0) {
        const x = this.dPos[k], y = this.dPos[k + 1], z = this.dPos[k + 2];
        const w = waterAt(x, z, this.here);
        if (w && y < w.surface) {
          const big = (this.dSize[i] - P.drops.size[0]) / (P.drops.size[1] - P.drops.size[0]);
          if (Math.random() < P.drops.ring * big * big) this.foam(x, w.surface, z, 0, 0, true, 0.35 + 0.4 * big, 0.4 + 0.8 * big);
          this.dLife[i] = 0;
          continue;
        }
        if (!w && y < groundHeight(x, z)) {
          this.dLife[i] = 0;
          continue;
        }
      }
      D.pos.set(this.dPos.subarray(k, k + 3), live * 3);
      D.vel.set([this.dVel[k], this.dVel[k + 1], this.dVel[k + 2], this.dSize[i]], live * 4);
      live++;
    }
    this.commit(D.mesh, live, ['iPos', 'iVel']);
  }

  private stepMist(dt: number, eye: THREE.Vector3): void {
    const M = this.drawM!;
    this.mOrder.length = 0;
    const drag = Math.exp(-2.2 * dt);
    const wind = CONFIG.smoke.wind;
    for (let i = 0; i < this.nM; i++) {
      if (this.mLife[i] <= 0) continue;
      this.mAge[i] += dt;
      if (this.mAge[i] >= this.mLife[i]) {
        this.mLife[i] = 0;
        continue;
      }
      const k = i * 3;
      this.mVel[k] = (this.mVel[k] - wind[0]) * drag + wind[0];
      this.mVel[k + 1] = (this.mVel[k + 1] - 0.15) * drag + 0.15;
      this.mVel[k + 2] = (this.mVel[k + 2] - wind[1]) * drag + wind[1];
      this.mPos[k] += this.mVel[k] * dt;
      this.mPos[k + 1] += this.mVel[k + 1] * dt;
      this.mPos[k + 2] += this.mVel[k + 2] * dt;
      this.mSpin[i] += (this.mSeed[i] - 0.5) * 0.8 * dt;
      this.mDist[i] = (this.mPos[k] - eye.x) ** 2 + (this.mPos[k + 1] - eye.y) ** 2 + (this.mPos[k + 2] - eye.z) ** 2;
      this.mOrder.push(i);
    }
    this.mOrder.sort((a, b) => this.mDist[b] - this.mDist[a]);
    const S = P.mist.size;
    for (let j = 0; j < this.mOrder.length; j++) {
      const i = this.mOrder[j];
      const u = this.mAge[i] / this.mLife[i];
      const size = S[0] + (S[1] - S[0]) * Math.sqrt(u) * (0.8 + 0.4 * this.mSeed[i]);
      M.pos.set(this.mPos.subarray(i * 3, i * 3 + 3), j * 3);
      M.look.set([1, u, this.mStrength[i] * Math.min(1, (S[0] * 2.5) / size), this.mSeed[i]], j * 4);
      M.turn[j * 2] = this.mSpin[i];
      M.turn[j * 2 + 1] = size;
    }
    M.uniforms.uTime.value = this.clock;
    this.commit(M.mesh, this.mOrder.length, ['iPos', 'iLook', 'iTurn']);
  }

  private stepFoam(dt: number): void {
    const F = this.drawF!;
    let live = 0;
    const settle = Math.exp(-1.2 * dt);
    for (let i = 0; i < this.nF; i++) {
      if (this.fLife[i] <= 0) continue;
      this.fAge[i] += dt;
      if (this.fAge[i] >= this.fLife[i]) {
        this.fLife[i] = 0;
        continue;
      }
      const k = i * 3;
      const q = i * 4;
      // Its own push dies away; the current carries it on.
      this.fVel[q] *= settle;
      this.fVel[q + 1] *= settle;
      this.fPos[k] += (this.fVel[q] + this.fVel[q + 2]) * dt;
      this.fPos[k + 2] += (this.fVel[q + 1] + this.fVel[q + 3]) * dt;
      // (Now and then, the water under it again: a burn runs downhill, and its current changes.)
      if ((i + this.frame) % 6 === 0 && (this.fVel[q + 2] !== 0 || this.fVel[q + 3] !== 0)) {
        const w = waterAt(this.fPos[k], this.fPos[k + 2], this.here);
        if (!w) {
          this.fLife[i] = 0;
          continue;
        }
        this.fPos[k + 1] = w.surface;
        this.fVel[q + 2] = w.current[0];
        this.fVel[q + 3] = w.current[1];
      }
      const u = this.fAge[i] / this.fLife[i];
      F.pos.set([this.fPos[k], this.fPos[k + 1] + 0.012 + 0.006 * this.fShape[q + 3], this.fPos[k + 2]], live * 3);
      const s0 = this.fShape[q], s1 = this.fShape[q + 1];
      const ring = this.fShape[q + 2];
      // (Foam spreads fast at first and then slowly; a ring widens evenly.)
      const size = s0 + (s1 - s0) * (ring > 0.5 ? u : Math.sqrt(u));
      F.shape.set([size, this.fShape[q + 3] * 6.283, ring, this.fShape[q + 3]], live * 4);
      F.look[live * 2] = u;
      F.look[live * 2 + 1] = this.fStrength[i];
      live++;
    }
    this.commit(F.mesh, live, ['iPos', 'iShape', 'iLook']);
  }

  private commit(mesh: THREE.Mesh, live: number, names: string[]): void {
    const geo = mesh.geometry as THREE.InstancedBufferGeometry;
    mesh.visible = live > 0;
    geo.instanceCount = live;
    if (!live) return;
    for (const a of names) {
      const at = geo.attributes[a] as THREE.InstancedBufferAttribute;
      at.clearUpdateRanges();
      at.addUpdateRange(0, live * at.itemSize);
      at.needsUpdate = true;
    }
  }
}

// ---- the drops -------------------------------------------------------------------------------

const DROP_VERT = /* glsl */ `
  attribute vec3 iPos;
  attribute vec4 iVel;   // velocity (world, m/s), size (m)
  uniform float uStreak;
  varying vec2 vUv;
  varying float vThin;
  #include <fog_pars_vertex>
  void main() {
    vUv = uv;
    vec4 mvPosition = modelViewMatrix * vec4(iPos, 1.0);
    // Its motion across the view: the drop is drawn as the line it makes in a moment.
    vec3 mv = (modelViewMatrix * vec4(iVel.xyz, 0.0)).xyz;
    vec2 d = mv.xy;
    float L = length(d);
    vec2 ax = L > 1e-4 ? d / L : vec2(0.0, 1.0);
    // (Across it, turned so the quad still faces the eye: the other way it is culled as its back.)
    vec2 ay = vec2(ax.y, -ax.x);
    float len = iVel.w + L * uStreak;
    mvPosition.xy += ax * position.y * len + ay * position.x * iVel.w;
    // (A long streak is the same water spread thinner.)
    vThin = clamp(iVel.w * 2.5 / len, 0.3, 1.0);
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }`;

const DROP_FRAG = /* glsl */ `
  uniform vec3 uSun;
  uniform vec3 uSky;
  uniform float uOpacity;
  varying vec2 vUv;
  varying float vThin;
  #include <fog_pars_fragment>
  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    if (r > 1.0) discard;
    // A clear drop: bright at its middle where it catches the light, its edge the sky's.
    float body = 1.0 - r * r;
    float core = pow(body, 3.0);
    vec3 col = vec3(0.86, 0.92, 0.96) * (uSky * 1.5 + uSun * (0.55 + 1.6 * core));
    gl_FragColor = vec4(col, uOpacity * vThin * (0.35 + 0.65 * body));
    #include <fog_fragment>
  }`;

// ---- foam and rings on the water -------------------------------------------------------------

const FOAM_VERT = /* glsl */ `
  attribute vec3 iPos;
  attribute vec4 iShape;  // size (m), turn (rad), ring (1) or foam (0), a random number
  attribute vec2 iLook;   // age share, strength
  varying vec2 vUv;
  varying vec2 vLace;
  varying vec4 vShape;
  varying vec2 vLook;
  #include <fog_pars_vertex>
  void main() {
    vUv = uv;
    vShape = iShape;
    vLook = iLook;
    float c = cos(iShape.y), s = sin(iShape.y);
    vec2 p = position.xy * iShape.x;
    vec3 world = iPos + vec3(c * p.x - s * p.y, 0.0, s * p.x + c * p.y);
    // (The lace is fixed to the water, not the patch, so it does not swim as the patch grows.)
    vLace = world.xz * 0.35 + iShape.w * 7.0;
    vec4 mvPosition = viewMatrix * vec4(world, 1.0);
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }`;

const FOAM_FRAG = /* glsl */ `
  uniform sampler2D uLace;
  uniform vec3 uSun;
  uniform vec3 uSky;
  uniform vec3 uSunDir;
  uniform float uBands;
  varying vec2 vUv;
  varying vec2 vLace;
  varying vec4 vShape;
  varying vec2 vLook;
  #include <fog_pars_fragment>
  void main() {
    vec2 p = vUv * 2.0 - 1.0;
    float r = length(p);
    if (r > 1.0) discard;
    float age = vLook.x;
    float a;
    vec3 light = uSun * (0.4 + 0.6 * max(uSunDir.y, 0.0)) + uSky * 1.4;
    if (uBands > 0.0) light = floor(light * uBands + 0.5) / uBands;
    vec3 col;
    if (vShape.z > 0.5) {
      // A ripple ring: a bright line of the sky in the water, thinning as it widens.
      float w = 0.08 + 0.1 * age;
      a = smoothstep(1.0 - 2.0 * w, 1.0 - w, r) * (1.0 - smoothstep(1.0 - w, 1.0, r));
      a *= (1.0 - age) * (1.0 - age) * vLook.y * 0.7;
      col = vec3(0.85, 0.9, 0.95) * light;
    } else {
      // Foam: thick when new, breaking up into lace (the walls between bubbles) and thinning as it ages.
      float lace = texture2D(uLace, vLace).b;
      float clump = texture2D(uLace, vLace * 0.29 + 0.17).a;
      float n = lace * 0.5 + clump * 0.7;
      float amount = (1.0 - r * r) * (1.0 - age) * (0.5 + 0.7 * vLook.y);
      float th = 1.25 - amount * 1.5;
      a = smoothstep(th, th + 0.4, n) * min(0.85, vLook.y * 1.4) * (1.0 - age * age);
      col = vec3(0.93, 0.95, 0.96) * light;
    }
    if (a < 0.004) discard;
    gl_FragColor = vec4(col, clamp(a, 0.0, 1.0));
    #include <fog_fragment>
  }`;

// ---- the bow wave ----------------------------------------------------------------------------

const WAVE_VERT = /* glsl */ `
  attribute vec3 wave;   // out share, foam, how much shows
  varying vec3 vWorld;
  varying vec3 vNormal;
  varying vec3 vWave;
  #include <fog_pars_vertex>
  void main() {
    vWorld = position;
    vNormal = normal;
    vWave = wave;
    vec4 mvPosition = viewMatrix * vec4(position, 1.0);
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }`;

const WAVE_FRAG = /* glsl */ `
  uniform vec3 uWater;
  uniform sampler2D uLace;
  uniform float uTime;
  varying vec3 vWorld;
  varying vec3 vNormal;
  varying vec3 vWave;
  ${WATER_SHADE}
  #include <fog_pars_fragment>
  void main() {
    if (vWave.z < 0.01) discard;
    vec3 n = normalize(vNormal);
    if (n.y < 0.0) n = -n;
    // Small ripples on it, and the foam's lace streaming out from her.
    vec2 rip = texture2D(uLace, vWorld.xz * 0.6 + vec2(uTime * 0.13, -uTime * 0.09)).rg - 0.5;
    n = normalize(n + vec3(-rip.x, 0.0, -rip.y) * 0.5);
    vec3 V = normalize(cameraPosition - vWorld);
    float foam = foamCover(uLace, vWorld.xz * 0.6 + vec2(uTime * 0.05, uTime * 0.11), vWave.y);
    vec3 col = waterShade(uWater, n, V, foam);
    float fres = pow(1.0 - clamp(dot(n, V), 0.0, 1.0), 5.0);
    float a = (0.8 + 0.2 * fres) * mix(1.0, 0.98, foam);
    gl_FragColor = vec4(col, clamp(a * vWave.z, 0.0, 1.0));
    #include <fog_fragment>
  }`;
