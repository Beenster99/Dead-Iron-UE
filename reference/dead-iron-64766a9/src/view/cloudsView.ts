import * as THREE from 'three';
import { CONFIG } from '../config';
import { CEL } from './celStyle';
import { DAY, LIGHT } from './skyView';

/**
 * Clouds (CONFIG.sky.clouds; owner, 22 Nov 2026: "polygon clouds, not needed: it can just be
 * shaders"). One flat sheet high above the estate's highest ground, kept centred over you, on
 * which a shader draws the clouds: a small picture of soft noise made once in code, read at one
 * or two sizes (`layers`, a tier setting) and drifted on the wind, thresholded into clouds
 * (`cover`; more under a grey sky). One draw call, four triangles' worth of points, and a
 * couple of looks into one picture for each point of sky it covers. They are lit as the ground
 * is (the sun's and the sky's light, LIGHT, and a share of their own, `glow`, less by night),
 * so they are white by day, warm at dusk and dark at night; thicker in the middle and a little
 * greyer there underneath; in the cel look with clean edges and two flat tones. They thin out
 * towards the sheet's edge (`reach`), so the sky meets the haze without a rim.
 */
export class CloudsView {
  readonly mesh: THREE.Mesh;
  /** How far the wind has carried the clouds (m, east and south). */
  readonly drift = new THREE.Vector2();
  private readonly uniforms: Record<string, THREE.IUniform>;

  /** `seed`: the estate's (its own sky); `top`: its highest ground (m). */
  constructor(seed: number, top: number) {
    const C = CONFIG.sky.clouds;
    const R = C.reach;
    // (A ring of 64 sides, flat, facing up and down: the sheet.)
    const geo = new THREE.CircleGeometry(R, 64).rotateX(-Math.PI / 2);
    // (Each estate's sky starts the picture at its own place.)
    let r = (seed * 48271 + 7) % 2147483647 || 1;
    const rnd = () => ((r = (r * 16807) % 2147483647) / 2147483647);
    this.uniforms = {
      noise: { value: noiseTexture() },
      drift: { value: this.drift },
      start: { value: new THREE.Vector2(rnd() * 5000, rnd() * 5000) },
      cover: { value: C.cover },
      tint: { value: new THREE.Color(CONFIG.terrain.colours.backdrop.cloud) },
      glow: { value: C.glow },
      sunDir: LIGHT.dir,
      sunLight: LIGHT.sun,
      skyLight: LIGHT.sky,
      day: DAY,
    };
    const f = (v: number): string => v.toFixed(5);
    const mat = new THREE.ShaderMaterial({
      uniforms: this.uniforms,
      transparent: true,
      depthWrite: false,
      side: THREE.DoubleSide,
      fog: false,
      vertexShader: `
varying vec3 vAt;
varying vec2 vOff;
void main() {
  vec4 w = modelMatrix * vec4(position, 1.0);
  vAt = w.xyz;
  vOff = position.xz;
  gl_Position = projectionMatrix * viewMatrix * w;
}`,
      fragmentShader: `
uniform sampler2D noise;
uniform vec2 drift;
uniform vec2 start;
uniform float cover;
uniform vec3 tint;
uniform float glow;
uniform vec3 sunDir;
uniform vec3 sunLight;
uniform vec3 skyLight;
uniform float day;
varying vec3 vAt;
varying vec2 vOff;
void main() {
  // Where in the clouds' picture this point of sky is: the world's place less the wind's drift.
  vec2 p = vAt.xz - drift + start;
  float n = texture2D(noise, p / ${f(C.scale)}).r;
${C.layers > 1 ? `  // (A second, smaller reading, turned and drifting a little faster: broken, frayed edges.)
  n = n * 0.68 + 0.32 * texture2D(noise, mat2(0.8, 0.6, -0.6, 0.8) * (p - drift * 0.4) / ${f(C.scale / 3.3)}).r;` : ''}
  // (Thinner towards the sheet's edge, so the clouds give out into the haze.)
  float away = length(vOff) / ${f(R)};
  float c = cover + 0.25 * smoothstep(0.55, 1.0, away);
${CEL ? `  float soft = fwidth(n) + 0.006;
  float a = smoothstep(c - soft, c + soft, n);
  float thick = step(c + 0.12, n);` : `  float a = smoothstep(c, c + 0.14, n);
  float thick = smoothstep(c + 0.05, c + 0.3, n);`}
  a *= 1.0 - smoothstep(0.75, 1.0, away);
  if (a < 0.003) discard;
  // Lit from above by the sun (seen from below, its light through them) and the sky, and a share of their own.
  vec3 lit = tint * (skyLight + sunLight * (0.35 + 0.65 * max(0.0, sunDir.y)) + glow * max(0.05, day));
  lit *= 1.0 - ${f(C.shade)} * thick;
  gl_FragColor = vec4(lit, a);
  // (Rolled off as the rest of the picture is, where the PC's tone mapping is on: view/postChain.ts.)
  #include <tonemapping_fragment>
}`,
    });
    this.mesh = new THREE.Mesh(geo, mat);
    this.mesh.position.y = top + C.height;
    this.mesh.frustumCulled = false;
    this.mesh.name = 'clouds';
  }

  private grey = 0;
  /** How grey the sky is (the weather's cloud, 0..1): more of the sky clouded, and darker. */
  setGrey(cloud: number): void {
    this.grey = Math.max(0, (cloud - 0.15) / 0.85);
  }

  update(dt: number, viewer: THREE.Vector3): void {
    const C = CONFIG.sky.clouds;
    this.drift.x += C.wind[0] * dt;
    this.drift.y += C.wind[1] * dt;
    this.mesh.position.x = viewer.x;
    this.mesh.position.z = viewer.z;
    // (Rain clouds: more of them, darker grey: sim/weather.ts cloud, by setGrey.)
    this.uniforms.cover.value = C.cover - 0.3 * this.grey;
    (this.uniforms.tint.value as THREE.Color).set(CONFIG.terrain.colours.backdrop.cloud).lerp(RAINCLOUD, this.grey * 0.8);
    this.uniforms.glow.value = C.glow * (1 - 0.5 * this.grey);
  }
}

const RAINCLOUD = new THREE.Color(0x6b7278);

/**
 * The clouds' picture: soft noise that repeats seamlessly (it is read over and over across the
 * sky), made once: four octaves of smoothly blended random heights on grids that divide its side.
 */
function noiseTexture(): THREE.DataTexture {
  const N = 128;
  let r = 12345;
  const rnd = () => ((r = (r * 16807) % 2147483647) / 2147483647);
  const out = new Float32Array(N * N);
  let amp = 1;
  let sum = 0;
  for (const cells of [4, 8, 16, 32]) {
    const g = Array.from({ length: cells * cells }, rnd);
    const at = (x: number, y: number) => g[(((y % cells) + cells) % cells) * cells + (((x % cells) + cells) % cells)];
    for (let y = 0; y < N; y++) {
      for (let x = 0; x < N; x++) {
        const fx = (x / N) * cells;
        const fy = (y / N) * cells;
        const x0 = Math.floor(fx);
        const y0 = Math.floor(fy);
        const sx = fx - x0;
        const sy = fy - y0;
        const ux = sx * sx * (3 - 2 * sx);
        const uy = sy * sy * (3 - 2 * sy);
        const top = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * ux;
        const bot = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * ux;
        out[y * N + x] += amp * (top + (bot - top) * uy);
      }
    }
    sum += amp;
    amp *= 0.5;
  }
  // (Stretched to fill 0..1, so `cover` means the same whatever the octaves made.)
  let lo = Infinity;
  let hi = -Infinity;
  for (const v of out) {
    lo = Math.min(lo, v);
    hi = Math.max(hi, v);
  }
  const data = new Uint8Array(N * N * 4);
  for (let i = 0; i < N * N; i++) {
    const v = Math.round(((out[i] - lo) / (hi - lo || sum)) * 255);
    data.set([v, v, v, 255], i * 4);
  }
  const tex = new THREE.DataTexture(data, N, N, THREE.RGBAFormat, THREE.UnsignedByteType);
  tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.generateMipmaps = true;
  tex.needsUpdate = true;
  return tex;
}
