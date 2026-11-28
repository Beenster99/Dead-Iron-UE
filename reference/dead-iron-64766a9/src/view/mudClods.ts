import * as THREE from 'three';
import { CONFIG } from '../config';
import { groundHeight } from '../sim/terrain';
import { CEL } from './celStyle';
import { LIGHT } from './skyView';

/**
 * THE PC'S MUD (docs/EFFECTS_PLAN.md stage FX1; CONFIG.spray.look `clods`, the high tier's; the
 * light tier keeps view/mudSpray.ts's dots). What a spinning wheel throws, drawn as mud:
 *
 * - CLODS: lumps of a few sizes, a few big ones and a great many fine specks, each a small
 *   solid shape with a ragged outline, rounded and lit by the sun and the sky as the solid world
 *   is, drawn along its own motion on the screen (a clod seen in one frame is a short smear:
 *   the water drops' way, view/waterSpray.ts). Solid, so they need no sorting. One draw call.
 * - SPLATS: where a clod comes down on the ground it leaves a dark, ragged blot lying on the
 *   slope there, which dries paler and fades over `splatLife` s. One draw call.
 *
 * How much is thrown, from where and which way is the model's (a wheel's slip and the softness
 * under it: app/App.ts markGround), exactly as for the dots. Drawing only: nothing here is felt
 * by a wheel. The clods fall under gravity with a little air drag (fine specks are slowed more).
 */
const C = CONFIG.spray;
const P = C.pc;

export class MudClods {
  /** What is put in the scene: the clods and the splats. */
  readonly object = new THREE.Group();
  private readonly clods: THREE.Mesh;
  private readonly splats: THREE.Mesh;
  private readonly n: number;
  private readonly pos: Float32Array;
  /** Per clod: velocity and size (the instances' own buffer: the shader smears it along its motion). */
  private readonly vel: Float32Array;
  private readonly seed: Float32Array;
  private readonly life: Float32Array;
  private next = 0;
  private owed = 0;
  /** Splats: centre (x, y, z) and size; slope (dy/dx, dy/dz), a random number, when it fell (s). */
  private readonly splatAt: Float32Array;
  private readonly splatLook: Float32Array;
  private nextSplat = 0;
  private clock = 0;
  private readonly uniforms: Record<string, THREE.IUniform>;

  constructor() {
    const n = (this.n = P.count);
    this.pos = new Float32Array(n * 3).fill(-9999);
    this.vel = new Float32Array(n * 4);
    this.seed = new Float32Array(n);
    this.life = new Float32Array(n);
    this.uniforms = {
      ...THREE.UniformsUtils.clone(THREE.UniformsLib.fog),
      uSunDir: LIGHT.dir,
      uSun: LIGHT.sun,
      uSky: LIGHT.sky,
      uGround: LIGHT.ground,
      uMud: { value: new THREE.Color(CONFIG.terrain.colours.spray) },
      uStreak: { value: P.streak },
      uBands: { value: CEL ? CONFIG.cel.bands : 0 },
      uTime: { value: 0 },
      uLife: { value: P.splatLife },
      uSplatAlpha: { value: P.splatOpacity },
    };
    const quad = new THREE.PlaneGeometry(1, 1);
    {
      const geo = new THREE.InstancedBufferGeometry();
      geo.index = quad.index;
      geo.setAttribute('position', quad.attributes.position);
      geo.setAttribute('uv', quad.attributes.uv);
      geo.setAttribute('iPos', new THREE.InstancedBufferAttribute(this.pos, 3).setUsage(THREE.DynamicDrawUsage));
      geo.setAttribute('iVel', new THREE.InstancedBufferAttribute(this.vel, 4).setUsage(THREE.DynamicDrawUsage));
      geo.setAttribute('iSeed', new THREE.InstancedBufferAttribute(this.seed, 1).setUsage(THREE.DynamicDrawUsage));
      geo.instanceCount = n;
      this.clods = new THREE.Mesh(geo, new THREE.ShaderMaterial({ fog: true, uniforms: this.uniforms, vertexShader: CLOD_VERT, fragmentShader: CLOD_FRAG }));
      this.clods.frustumCulled = false;
      this.clods.name = 'mudClods';
    }
    {
      const m = P.splats;
      this.splatAt = new Float32Array(m * 4).fill(-9999);
      this.splatLook = new Float32Array(m * 4);
      // (Lying flat: x and z along the ground.)
      const flat = new THREE.PlaneGeometry(1, 1).rotateX(-Math.PI / 2);
      const geo = new THREE.InstancedBufferGeometry();
      geo.index = flat.index;
      geo.setAttribute('position', flat.attributes.position);
      geo.setAttribute('uv', flat.attributes.uv);
      geo.setAttribute('iAt', new THREE.InstancedBufferAttribute(this.splatAt, 4).setUsage(THREE.DynamicDrawUsage));
      geo.setAttribute('iLook', new THREE.InstancedBufferAttribute(this.splatLook, 4).setUsage(THREE.DynamicDrawUsage));
      geo.instanceCount = m;
      // (Just over the ground, and drawn after it without writing depth, so it never fights it.)
      const mat = new THREE.ShaderMaterial({ fog: true, transparent: true, depthWrite: false, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2, uniforms: this.uniforms, vertexShader: SPLAT_VERT, fragmentShader: SPLAT_FRAG });
      this.splats = new THREE.Mesh(geo, mat);
      this.splats.frustumCulled = false;
      this.splats.name = 'mudSplats';
      this.splats.renderOrder = 1;
    }
    this.object.add(this.clods, this.splats);
    this.clods.visible = false;
  }

  /**
   * A wheel slipping at `slip` m/s on ground of this softness, its contact at `at`, the tread
   * moving along `back` (unit, the way the mud goes), `side` across. Call once per wheel per frame.
   */
  emit(at: THREE.Vector3, back: THREE.Vector3, side: THREE.Vector3, slip: number, softness: number, dt: number): void {
    const strength = Math.min(6, Math.abs(slip)) * Math.max(0, softness - 0.1);
    this.owed += strength * P.rate * dt;
    while (this.owed >= 1) {
      this.owed -= 1;
      const i = this.next;
      this.next = (this.next + 1) % this.n;
      // Mostly specks, some lumps, a few clods: the square of a random number between the two sizes.
      const u = Math.random();
      const size = P.size[0] + (P.size[1] - P.size[0]) * u * u;
      // (A big clod leaves slower and lower than the fine stuff, which flies.)
      const speed = (1.2 + Math.min(5, Math.abs(slip)) * (0.4 + 0.6 * Math.random())) * (1.15 - 0.5 * u);
      const spread = (Math.random() - 0.5) * 1.6;
      this.pos.set([at.x + side.x * spread * 0.14, at.y + 0.05, at.z + side.z * spread * 0.14], i * 3);
      this.vel.set([back.x * speed + side.x * spread, 1.2 + Math.random() * speed * 0.9, back.z * speed + side.z * spread, size], i * 4);
      this.seed[i] = Math.random();
      this.life[i] = P.life;
    }
  }

  update(dt: number): void {
    this.clock += dt;
    this.uniforms.uTime.value = this.clock;
    (this.uniforms.uMud.value as THREE.Color).setHex(CONFIG.terrain.colours.spray);
    let live = 0;
    let fell = false;
    for (let i = 0; i < this.n; i++) {
      if (this.life[i] <= 0) continue;
      const k = i * 3;
      const q = i * 4;
      this.life[i] -= dt;
      const size = this.vel[q + 3];
      // The air slows the fine specks most (drag goes with area, weight with volume).
      const drag = Math.exp((-P.drag * dt * P.size[0]) / size);
      this.vel[q] *= drag;
      this.vel[q + 2] *= drag;
      this.vel[q + 1] = this.vel[q + 1] * drag - 9.81 * dt;
      this.pos[k] += this.vel[q] * dt;
      this.pos[k + 1] += this.vel[q + 1] * dt;
      this.pos[k + 2] += this.vel[q + 2] * dt;
      let gone = this.life[i] <= 0;
      // Coming down, it lands: a splat where it fell (the bigger ones; a share of the specks).
      if (!gone && this.vel[q + 1] < 0) {
        const g = groundHeight(this.pos[k], this.pos[k + 2]);
        if (this.pos[k + 1] <= g) {
          gone = true;
          if (size > P.splatFrom || Math.random() < P.splatShare) {
            this.splat(this.pos[k], g, this.pos[k + 2], size);
            fell = true;
          }
        }
      }
      if (gone) {
        this.life[i] = 0;
        this.pos[k + 1] = -9999;
      } else live++;
    }
    this.clods.visible = live > 0;
    if (live > 0 || this.wasLive) for (const a of ['iPos', 'iVel', 'iSeed']) (this.clods.geometry.attributes[a] as THREE.BufferAttribute).needsUpdate = true;
    this.wasLive = live > 0;
    if (fell) for (const a of ['iAt', 'iLook']) (this.splats.geometry.attributes[a] as THREE.BufferAttribute).needsUpdate = true;
  }
  private wasLive = false;

  /** A blot on the ground at a place, lying on the slope there. */
  private splat(x: number, y: number, z: number, size: number): void {
    const j = this.nextSplat;
    this.nextSplat = (this.nextSplat + 1) % P.splats;
    const across = size * P.splatSize * (0.7 + 0.6 * Math.random());
    const e = 0.2;
    this.splatAt.set([x, y, z, across], j * 4);
    this.splatLook.set([(groundHeight(x + e, z) - groundHeight(x - e, z)) / (2 * e), (groundHeight(x, z + e) - groundHeight(x, z - e)) / (2 * e), Math.random(), this.clock], j * 4);
  }
}

// A number 0..1 from a place (the usual sine hash), and a smooth noise of it.
const NOISE = /* glsl */ `
  float hash2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
  float noise2(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash2(i), hash2(i + vec2(1.0, 0.0)), f.x), mix(hash2(i + vec2(0.0, 1.0)), hash2(i + vec2(1.0, 1.0)), f.x), f.y);
  }`;

const CLOD_VERT = /* glsl */ `
  attribute vec3 iPos;
  attribute vec4 iVel;   // velocity (world, m/s), size (m)
  attribute float iSeed;
  uniform float uStreak;
  varying vec2 vUv;
  varying float vSeed;
  varying vec2 vAxis;    // the way it is smeared, on the screen
  varying float vLong;   // how many times longer than wide it is drawn
  #include <fog_pars_vertex>
  void main() {
    vUv = uv - 0.5;
    vSeed = iSeed;
    vec4 mvPosition = modelViewMatrix * vec4(iPos, 1.0);
    // Its motion across the view: drawn as the short smear it makes in a moment.
    vec2 d = (modelViewMatrix * vec4(iVel.xyz, 0.0)).xy;
    float L = length(d);
    vec2 ax = L > 1e-4 ? d / L : vec2(0.0, 1.0);
    vec2 ay = vec2(ax.y, -ax.x);
    float len = iVel.w + min(L * uStreak, iVel.w * 3.0);
    mvPosition.xy += ax * position.y * len + ay * position.x * iVel.w;
    vAxis = ax;
    vLong = len / iVel.w;
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }`;

const CLOD_FRAG = /* glsl */ `
  uniform vec3 uSunDir;
  uniform vec3 uSun;
  uniform vec3 uSky;
  uniform vec3 uGround;
  uniform vec3 uMud;
  uniform float uBands;
  varying vec2 vUv;
  varying float vSeed;
  varying vec2 vAxis;
  varying float vLong;
  #include <fog_pars_fragment>
  ${NOISE}
  void main() {
    // A lump: a disc with a ragged edge (each clod its own), drawn out along its motion.
    vec2 p = vUv * 2.0;
    float r = length(p);
    float ang = atan(p.y, p.x);
    float edge = 0.72 + 0.28 * noise2(vec2(ang * 1.6 + vSeed * 40.0, vSeed * 17.0));
    if (r > edge) discard;
    // Rounded: lit as a little ball would be (its facing from where on the disc the point is),
    // by the sun, the sky above and the ground's glow below.
    float h = sqrt(max(0.0, 1.0 - (r / edge) * (r / edge)));
    vec2 across = vec2(p.x, p.y / max(1.0, vLong * 0.6));
    vec3 n = normalize(vec3(vAxis.y * across.x + vAxis.x * across.y, -vAxis.x * across.x + vAxis.y * across.y, h + 0.25));
    vec3 sunV = normalize((viewMatrix * vec4(uSunDir, 0.0)).xyz);
    float lit = max(0.0, dot(n, sunV));
    if (uBands > 0.0) lit = floor(lit * uBands + 0.5) / uBands;
    vec3 up = normalize((viewMatrix * vec4(0.0, 1.0, 0.0, 0.0)).xyz);
    vec3 ambient = mix(uGround, uSky, 0.5 + 0.5 * dot(n, up));
    // Wet mud: dark, each clod a little its own shade, and a small bright point where the sun is off its wet face.
    vec3 mud = uMud * (0.8 + 0.3 * fract(vSeed * 7.31));
    float glint = uBands > 0.0 ? 0.0 : pow(max(0.0, dot(n, normalize(sunV + vec3(0.0, 0.0, 1.0)))), 24.0) * 0.35;
    gl_FragColor = vec4(mud * (uSun * lit + ambient) + uSun * glint, 1.0);
    #include <fog_fragment>
  }`;

const SPLAT_VERT = /* glsl */ `
  attribute vec4 iAt;    // centre (world), size across (m)
  attribute vec4 iLook;  // the ground's slope (dy/dx, dy/dz), a random number, when it fell (s)
  varying vec2 vUv;
  varying vec2 vLook;
  #include <fog_pars_vertex>
  void main() {
    vUv = uv - 0.5;
    vLook = iLook.zw;
    vec2 off = position.xz * iAt.w;
    // Lying on the slope there, a finger's width over it.
    vec3 at = iAt.xyz + vec3(off.x, dot(iLook.xy, off) + 0.02, off.y);
    vec4 mvPosition = modelViewMatrix * vec4(at, 1.0);
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }`;

const SPLAT_FRAG = /* glsl */ `
  uniform vec3 uSunDir;
  uniform vec3 uSun;
  uniform vec3 uSky;
  uniform vec3 uMud;
  uniform float uTime;
  uniform float uLife;
  uniform float uSplatAlpha;
  varying vec2 vUv;
  varying vec2 vLook;
  #include <fog_pars_fragment>
  ${NOISE}
  void main() {
    float age = clamp((uTime - vLook.y) / uLife, 0.0, 1.0);
    // A blot with fingers: a disc whose edge goes in and out round it, and a few flung specks beyond.
    vec2 p = vUv * 2.0;
    float r = length(p);
    float ang = atan(p.y, p.x);
    float edge = 0.45 + 0.4 * noise2(vec2(ang * 2.2 + vLook.x * 50.0, vLook.x * 9.0));
    float body = 1.0 - smoothstep(edge - 0.08, edge, r);
    float specks = step(0.86, noise2(p * 7.0 + vLook.x * 30.0)) * (1.0 - smoothstep(0.7, 1.0, r));
    float a = max(body, specks);
    if (a < 0.02) discard;
    // A thin smear over the ground, not a hole in it: see-through (splatOpacity), a little darker
    // wet when it lands, drying paler, then trodden and weathered away.
    vec3 mud = uMud * mix(0.85, 1.1, smoothstep(0.0, 0.4, age));
    vec3 col = mud * (uSun * max(0.0, uSunDir.y) + uSky);
    gl_FragColor = vec4(col, a * uSplatAlpha * (1.0 - smoothstep(0.35, 1.0, age)));
    #include <fog_fragment>
  }`;
