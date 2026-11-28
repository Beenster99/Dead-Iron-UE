import * as THREE from 'three';
import { CONFIG } from '../config';
import { CEL } from './celStyle';
import { DAY, LIGHT } from './skyView';

/**
 * THE PRESSURE WASHER'S JET (effects FX1; the owner: "because it's a pressure washer, use shaders
 * and textures like a sheet that comes out, instead of particles, both for PC and Quest").
 *
 * A fan nozzle throws a thin flat sheet of water that widens as it goes and breaks up into
 * streaks and drops toward its end. Drawn as two shapes, each a handful of triangles:
 * - THE SHEET: a strip from the nozzle to where the water meets something (or `CONFIG.wash.reach`
 *   on), as wide as the fan has spread there. Turned about its own line to face the eye, so it is
 *   never seen edge on. Its shader draws the water racing along it: streaks moving outward fast,
 *   a brighter core, ragged edges, and past half way the sheet tearing into drops.
 * - THE SPLASH: where it meets a truck, a disc facing the eye of water thrown back out, in rays
 *   that move outward and fray; with nothing met, none.
 * Both lit as the solid world is (the sun and the sky's light) and in the cel look cut into flat
 * tones. Two draw calls while you spray, none otherwise. The same on every tier: it costs little.
 *
 * Drawing only. Shown for the frame it is told to (`spray`), hidden on the next unless told again.
 */
const W = () => CONFIG.wash;

export class WashJet {
  readonly object = new THREE.Group();
  private readonly sheet: THREE.Mesh;
  private readonly splash: THREE.Mesh;
  private readonly uniforms: Record<string, THREE.IUniform>;
  private clock = 0;
  private shown = false;

  constructor() {
    this.uniforms = {
      ...THREE.UniformsUtils.clone(THREE.UniformsLib.fog),
      uFrom: { value: new THREE.Vector3() },
      uTo: { value: new THREE.Vector3() },
      uWidth: { value: new THREE.Vector2(0.004, 0.2) },
      uTime: { value: 0 },
      uMet: { value: 0 },
      uSunDir: LIGHT.dir,
      uSun: LIGHT.sun,
      uSky: LIGHT.sky,
      uDay: DAY,
      uBands: { value: CEL ? 1 : 0 },
      uSize: { value: 0.5 },
    };
    // (Across x -0.5..0.5, along y 0..1; cut along its length so the widening follows a curve.)
    const strip = new THREE.PlaneGeometry(1, 1, 1, 12).translate(0, 0.5, 0);
    this.sheet = new THREE.Mesh(strip, new THREE.ShaderMaterial({ transparent: true, depthWrite: false, side: THREE.DoubleSide, forceSinglePass: true, fog: true, uniforms: this.uniforms, vertexShader: SHEET_VERT, fragmentShader: SHEET_FRAG }));
    this.splash = new THREE.Mesh(new THREE.PlaneGeometry(1, 1), new THREE.ShaderMaterial({ transparent: true, depthWrite: false, fog: true, uniforms: this.uniforms, vertexShader: SPLASH_VERT, fragmentShader: SPLASH_FRAG }));
    for (const m of [this.sheet, this.splash]) {
      m.frustumCulled = false;
      m.renderOrder = 6;
      m.userData.noInk = true;
      m.userData.noShadow = true;
    }
    this.sheet.name = 'washSheet';
    this.splash.name = 'washSplash';
    this.object.add(this.sheet, this.splash);
    this.object.visible = false;
  }

  /** Water from `from` along `dir` (unit, world) this frame, meeting something at `to` (world), or nothing within reach. */
  spray(from: THREE.Vector3, dir: THREE.Vector3, to: THREE.Vector3 | null): void {
    const C = W();
    const end = to ?? from.clone().addScaledVector(dir, C.reach);
    this.uniforms.uFrom.value.copy(from);
    this.uniforms.uTo.value.copy(end);
    // The fan spreads at its angle: as wide at its end as that, from a nozzle's width.
    const len = from.distanceTo(end);
    (this.uniforms.uWidth.value as THREE.Vector2).set(C.jet.nozzle, C.jet.nozzle + 2 * len * Math.tan((C.jet.fanDeg * Math.PI) / 360));
    this.uniforms.uMet.value = to ? 1 : 0;
    this.uniforms.uSize.value = C.jet.splash;
    this.splash.visible = !!to;
    this.shown = true;
  }

  /** Each frame, after any `spray`: shown only if it was sprayed this frame. */
  update(dt: number): void {
    this.clock += dt;
    this.uniforms.uTime.value = this.clock;
    this.object.visible = this.shown;
    this.shown = false;
  }
}

// A number 0..1 from a place, and a smooth noise of it.
const NOISE = /* glsl */ `
  float jetHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
  float jetNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(jetHash(i), jetHash(i + vec2(1.0, 0.0)), f.x), mix(jetHash(i + vec2(0.0, 1.0)), jetHash(i + vec2(1.0, 1.0)), f.x), f.y);
  }`;

// Water's colour lit: the sun on it and the sky's light through it, a little blue; at night dim.
const LIT = /* glsl */ `
  vec3 jetLit(float bright) {
    float sunUp = max(0.0, uSunDir.y);
    vec3 c = vec3(0.86, 0.92, 0.98) * (uSun * (0.5 + 0.5 * sunUp) + uSky * 1.1);
    if (uBands > 0.0) bright = bright > 0.55 ? 1.0 : 0.75;
    return c * bright;
  }`;

const SHEET_VERT = /* glsl */ `
  uniform vec3 uFrom;
  uniform vec3 uTo;
  uniform vec2 uWidth;
  varying vec2 vUv;
  varying float vLen;
  #include <fog_pars_vertex>
  void main() {
    vec3 axis = uTo - uFrom;
    float len = max(1e-3, length(axis));
    vec3 a = axis / len;
    // Turned about its own line to face the eye (never seen edge on).
    vec3 toEye = cameraPosition - mix(uFrom, uTo, position.y);
    vec3 side = cross(a, toEye);
    side = length(side) > 1e-5 ? normalize(side) : vec3(1.0, 0.0, 0.0);
    // (Widening fast at first, as a fan does, then steadily.)
    float w = mix(uWidth.x, uWidth.y, position.y);
    vec3 p = uFrom + axis * position.y + side * position.x * w;
    vUv = vec2(position.x * 2.0, position.y);
    vLen = len;
    vec4 mvPosition = viewMatrix * vec4(p, 1.0);
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }`;

const SHEET_FRAG = /* glsl */ `
  uniform float uTime;
  uniform float uMet;
  uniform vec3 uSunDir;
  uniform vec3 uSun;
  uniform vec3 uSky;
  uniform float uDay;
  uniform float uBands;
  varying vec2 vUv;
  varying float vLen;
  #include <fog_pars_fragment>
  ${NOISE}
  ${LIT}
  void main() {
    float u = vUv.x;           // across, -1..1
    float v = vUv.y;           // along, 0 at the nozzle .. 1 at its end
    float along = v * vLen;    // metres from the nozzle
    // Streaks racing out along it: noise stretched along the sheet and moved outward fast.
    float s1 = jetNoise(vec2(u * 9.0, along * 1.5 - uTime * 28.0));
    float s2 = jetNoise(vec2(u * 23.0 + 7.0, along * 3.0 - uTime * 41.0));
    float streak = s1 * 0.6 + s2 * 0.4;
    // A solid core near the nozzle, thinning to the edges; the edges ragged.
    float edge = 1.0 - smoothstep(0.55 + 0.35 * (1.0 - v), 1.0, abs(u) + (s2 - 0.5) * 0.25);
    float body = edge * mix(0.95, 0.55 + 0.6 * streak, smoothstep(0.0, 0.35, v));
    // Past half way it tears into drops: only the thick of the streaks is left.
    float tear = smoothstep(0.35, 0.95, v);
    float drops = step(1.0 - 0.75 * (1.0 - tear * 0.7), jetNoise(vec2(u * 30.0, along * 12.0 - uTime * 36.0)) * 0.6 + streak * 0.6);
    float a = mix(body, body * drops, tear);
    // Thinned near its very end where it has not met anything (it falls apart in the air).
    a *= 1.0 - (1.0 - uMet) * smoothstep(0.75, 1.0, v);
    a *= 0.85;
    if (uBands > 0.0) a = a > 0.3 ? 0.8 : 0.0;
    if (a < 0.02) discard;
    gl_FragColor = vec4(jetLit(0.85 + 0.3 * streak) * mix(1.0, uDay, 0.5), a);
    #include <fog_fragment>
  }`;

const SPLASH_VERT = /* glsl */ `
  uniform vec3 uTo;
  uniform float uSize;
  varying vec2 vUv;
  #include <fog_pars_vertex>
  void main() {
    vUv = position.xy * 2.0;
    // A disc facing the eye, at where the water meets.
    vec4 mvPosition = viewMatrix * vec4(uTo, 1.0);
    mvPosition.xy += position.xy * uSize;
    // (Drawn a little toward the eye, so the surface it meets does not cut it in half.)
    mvPosition.xyz += normalize(-mvPosition.xyz) * 0.12;
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }`;

const SPLASH_FRAG = /* glsl */ `
  uniform float uTime;
  uniform vec3 uSunDir;
  uniform vec3 uSun;
  uniform vec3 uSky;
  uniform float uDay;
  uniform float uBands;
  varying vec2 vUv;
  #include <fog_pars_fragment>
  ${NOISE}
  ${LIT}
  void main() {
    float r = length(vUv);
    if (r > 1.0) discard;
    float ang = atan(vUv.y, vUv.x);
    // Rays of water thrown out from the middle, moving outward and flickering.
    float rays = jetNoise(vec2(ang * 7.0, r * 3.0 - uTime * 9.0));
    float fine = jetNoise(vec2(ang * 19.0 + 3.0, r * 8.0 - uTime * 15.0));
    float core = 1.0 - smoothstep(0.0, 0.35, r);
    float a = max(core * 0.9, step(0.45 + 0.5 * r, rays * 0.65 + fine * 0.45)) * (1.0 - smoothstep(0.6, 1.0, r));
    if (uBands > 0.0) a = a > 0.3 ? 0.8 : 0.0;
    if (a < 0.02) discard;
    gl_FragColor = vec4(jetLit(0.9 + 0.2 * fine) * mix(1.0, uDay, 0.5), a * 0.85);
    #include <fog_fragment>
  }`;
