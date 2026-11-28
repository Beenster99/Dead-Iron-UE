import * as THREE from 'three';
import { CONFIG } from '../config';
import { DAY } from './skyView';

/**
 * Rain (run 3, W1): streaks falling in a box round your eyes, all of them one draw call. Each
 * streak's place is worked out on the graphics card from its own fixed random numbers and the
 * time, wrapped into the box round the eyes, so nothing is moved on the processor however much
 * rain there is. How many show goes with the rain falling now (the rest are folded away to
 * nothing). Drawing only: the wetness of the ground is the simulation's (sim/weather.ts).
 * The light tier has fewer streaks in a smaller box (CONFIG.weather.view, set by the tiers).
 */
export class RainView {
  readonly lines: THREE.LineSegments;
  private readonly u = {
    centre: { value: new THREE.Vector3() },
    time: { value: 0 },
    amount: { value: 0 },
    dayLight: DAY,
  };

  constructor() {
    const V = CONFIG.weather.view;
    const n = V.drops;
    const pos = new Float32Array(n * 2 * 3);
    const seed = new Float32Array(n * 2 * 4);
    let s = 12345;
    const rnd = () => ((s = (s * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
    for (let i = 0; i < n; i++) {
      const a = [rnd(), rnd(), rnd(), rnd()];
      for (let e = 0; e < 2; e++) {
        seed.set(a, (i * 2 + e) * 4);
        // (`position.y` marks the streak's two ends: 0 its head, 1 its tail.)
        pos[(i * 2 + e) * 3 + 1] = e;
      }
    }
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    geo.setAttribute('seed', new THREE.BufferAttribute(seed, 4));
    const mat = new THREE.LineBasicMaterial({ color: 0xc8d2dc, transparent: true, opacity: 0.55, depthWrite: false, fog: true });
    const box = V.box.toFixed(2);
    mat.onBeforeCompile = (shader) => {
      Object.assign(shader.uniforms, this.u);
      shader.vertexShader = shader.vertexShader
        .replace('#include <common>', '#include <common>\nattribute vec4 seed;\nuniform vec3 centre;\nuniform float time;\nuniform float amount;')
        .replace(
          '#include <begin_vertex>',
          `// Wrapped into a box round the eyes: each streak keeps its own place in the world as you move.
  float B = ${box};
  vec3 at = seed.xyz * B - vec3(0.0, time * ${V.fall.toFixed(2)} * (0.85 + 0.3 * seed.w), 0.0);
  // (Blown a little: a slant from the wind.)
  at.xz += vec2(0.18, 0.07) * at.y;
  vec3 transformed = centre + mod(at - centre + 0.5 * B, B) - 0.5 * B;
  transformed.y -= position.y * ${V.streak.toFixed(2)};
  // (Only a share of them falling, as the rain is heavy; the rest folded to nothing far above.)
  if (seed.w > amount) transformed = centre + vec3(0.0, 1e4, 0.0);`,
        );
      shader.fragmentShader = shader.fragmentShader
        .replace('#include <common>', '#include <common>\nuniform float dayLight;')
        .replace('#include <color_fragment>', '#include <color_fragment>\ndiffuseColor.rgb *= dayLight;');
    };
    this.lines = new THREE.LineSegments(geo, mat);
    this.lines.name = 'rain';
    this.lines.frustumCulled = false;
    this.lines.renderOrder = 2;
    this.lines.visible = false;
  }

  /** `rain`: how hard it is raining now, 0..1 (sim/weather.ts weatherNow). */
  update(dt: number, eyes: THREE.Vector3, rain: number): void {
    this.u.time.value = (this.u.time.value + dt) % 3600;
    this.u.centre.value.copy(eyes);
    this.u.amount.value = Math.min(1, rain);
    this.lines.visible = rain > 0.01;
  }
}
