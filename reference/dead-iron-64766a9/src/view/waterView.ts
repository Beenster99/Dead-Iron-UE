import * as THREE from 'three';
import { CONFIG } from '../config';
import { DAY } from './skyView';
import { groundHeight } from '../sim/terrain';
import { REGION } from '../world/region';
import { WATER_SHADE, ripples, waterUniforms } from './waterShade';
import { len2 } from '../core/math';

/**
 * Running and standing water, for the look of the place: each burn as a ribbon lying in its
 * channel, white where it falls steeply (a waterfall, where the ground drops away under it),
 * and each tarn as a flat sheet. All of it one mesh and one draw call. Bands of light drift
 * down the burns so they are seen to run. Nothing is modelled in it: a wheel in a burn is on
 * its soft bed, as before.
 *
 * In spate (run 3, W1: sim/weather.ts `flood`) the whole of it stands higher by `flood.rise`
 * m at the full, raised on the graphics card: each point is lifted to its own surface plus the
 * rise. Each burn and tarn has an outer edge `flood.widen` m beyond the drawn one, buried
 * under the bank as designed; risen, it comes up level with the water, and the bank hides it
 * where the ground still stands above (as sim/water.ts says where the water reaches).
 *
 * Two looks, a tier setting (CONFIG.waterLook.look): `flat`, the light tier's (the Quest's), as
 * above; `lit`, the PC's: the same mesh lit by view/waterShade.ts's rule (the sky reflected,
 * more at a glancing look; the sun glinting off small ripples; the water's own colour lit as
 * the ground is), the ripples carried downstream at each burn's own current (a tarn's by a
 * light wind), and the white water on falls broken into moving foam instead of plain white.
 */
export class WaterView {
  readonly mesh: THREE.Mesh | null = null;
  private readonly time = { value: 0 };
  /** How far the water stands above its designed level now (m). */
  private readonly rise = { value: 0 };

  constructor() {
    const S = CONFIG.scenery;
    const blue = new THREE.Color(S.water);
    const white = new THREE.Color(S.whiteWater);
    const pos: number[] = [];
    const col: number[] = [];
    const run: number[] = [];
    const surf: number[] = [];
    // (How high each point may rise: an outer edge no higher than the ground under it, so where the ground falls away beyond a bank the risen water does not hang in the air.)
    const cap: number[] = [];
    /** (The lit look) the water's motion here (m/s, x and z) and how much of it is white water (0..1). */
    const flow: number[] = [];
    const whiteAt: number[] = [];
    const lit = CONFIG.waterLook.look === 'lit';
    const W = CONFIG.waterLook;
    const idx: number[] = [];
    const widen = CONFIG.weather.flood.widen;
    const c = new THREE.Color();
    for (const stream of REGION.streams) {
      const pts = stream.pts;
      let along = 0;
      // (Which way is downstream along its points: toward its lower end. Its current's speed at the middle.)
      const lvl = (k: number): number => stream.surface?.[k] ?? groundHeight(pts[k][0], pts[k][1]);
      const down = lvl(pts.length - 1) <= lvl(0) ? 1 : -1;
      const speed = stream.current ?? 0.4;
      for (let i = 0; i < pts.length; i++) {
        // (Its surface as the place gives it: a made estate's water over its bed, W2.)
        const level = (k: number): number => stream.surface?.[k] ?? groundHeight(pts[k][0], pts[k][1]) + 0.22;
        const a = pts[Math.max(0, i - 1)];
        const b = pts[Math.min(pts.length - 1, i + 1)];
        const l = len2(b[0] - a[0], b[1] - a[1]) || 1;
        const nx = -(b[1] - a[1]) / l;
        const nz = (b[0] - a[0]) / l;
        const [x, z] = pts[i];
        const y = level(i);
        // How steeply it falls here: white water on a steep bed.
        const fall = Math.abs(level(Math.min(pts.length - 1, i + 1)) - level(Math.max(0, i - 1))) / l;
        const wh = Math.min(1, Math.max(0, (fall - S.fallSlope * 0.5) / (S.fallSlope * 0.5)));
        c.copy(blue).lerp(white, lit ? 0 : wh);
        // (Faster where it falls steeply.)
        const fx = ((b[0] - a[0]) / l) * down * speed * (1 + 2 * wh);
        const fz = ((b[1] - a[1]) / l) * down * speed * (1 + 2 * wh);
        if (i) along += len2(x - pts[i - 1][0], z - pts[i - 1][1]);
        const base = pos.length / 3;
        // (Four points across: the outer edge, buried, then the drawn edge, on each side.)
        for (const [side, out] of [[-1, 1], [-1, 0], [1, 0], [1, 1]]) {
          const px = x + nx * side * (stream.width + out * widen);
          const pz = z + nz * side * (stream.width + out * widen);
          pos.push(px, out ? Math.min(y, groundHeight(px, pz) - 0.3) : Math.max(y, groundHeight(px, pz) - 0.05), pz);
          col.push(c.r, c.g, c.b);
          run.push(along);
          surf.push(y);
          cap.push(out ? groundHeight(px, pz) + 0.05 : 1e6);
          // (Slack at its edges, as sim/water.ts has it.)
          flow.push(fx * (out ? 0.1 : 0.35), fz * (out ? 0.1 : 0.35));
          whiteAt.push(wh);
        }
        if (i < pts.length - 1) for (let k = 0; k < 3; k++) idx.push(base + k, base + 4 + k, base + k + 1, base + k + 1, base + 4 + k, base + 5 + k);
      }
    }
    for (const t of REGION.tarns) {
      const base = pos.length / 3;
      pos.push(t.x, t.y, t.z);
      col.push(blue.r * 0.85, blue.g * 0.9, blue.b);
      run.push(-1e6);
      surf.push(t.y);
      cap.push(1e6);
      flow.push(W.wind * 0.7, W.wind * 0.7);
      whiteAt.push(0);
      const n = 20;
      for (let k = 0; k < n; k++) {
        const a = (k / n) * Math.PI * 2;
        pos.push(t.x + Math.cos(a) * t.r, t.y, t.z + Math.sin(a) * t.r);
        col.push(blue.r, blue.g, blue.b);
        run.push(-1e6);
        surf.push(t.y);
        cap.push(1e6);
        flow.push(W.wind * 0.7, W.wind * 0.7);
        whiteAt.push(0);
        idx.push(base, base + 1 + ((k + 1) % n), base + 1 + k);
      }
      // (Its outer ring, buried until it rises.)
      for (let k = 0; k < n; k++) {
        const a = (k / n) * Math.PI * 2;
        const px = t.x + Math.cos(a) * (t.r + widen);
        const pz = t.z + Math.sin(a) * (t.r + widen);
        pos.push(px, Math.min(t.y, groundHeight(px, pz) - 0.3), pz);
        col.push(blue.r, blue.g, blue.b);
        run.push(-1e6);
        surf.push(t.y);
        cap.push(groundHeight(px, pz) + 0.05);
        flow.push(W.wind * 0.7, W.wind * 0.7);
        whiteAt.push(0);
        const i0 = base + 1 + k;
        const i1 = base + 1 + ((k + 1) % n);
        idx.push(i0, i1, i0 + n, i1, i1 + n, i0 + n);
      }
    }
    if (!idx.length) return;
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    geo.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
    geo.setAttribute('run', new THREE.Float32BufferAttribute(run, 1));
    geo.setAttribute('surf', new THREE.Float32BufferAttribute(surf, 1));
    geo.setAttribute('cap', new THREE.Float32BufferAttribute(cap, 1));
    geo.setIndex(idx);
    if (lit) {
      geo.setAttribute('flow', new THREE.Float32BufferAttribute(flow, 2));
      geo.setAttribute('white', new THREE.Float32BufferAttribute(whiteAt, 1));
      const uniforms = { ...waterUniforms(), uTime: this.time, uRise: this.rise, uRip: { value: ripples() }, uRipple: { value: W.ripple } };
      const mat = new THREE.ShaderMaterial({ uniforms, vertexColors: true, transparent: true, side: THREE.DoubleSide, forceSinglePass: true, depthWrite: false, fog: true, vertexShader: LIT_VERT, fragmentShader: LIT_FRAG });
      this.mesh = new THREE.Mesh(geo, mat);
      this.mesh.name = 'water';
      this.mesh.frustumCulled = false;
      this.mesh.renderOrder = 1;
      return;
    }
    // (Drawn once, both faces at once: three.js otherwise draws a see-through two-sided sheet twice a
    // frame and looks up its shader again for each, and drew the burns twice: change set 254.)
    const mat = new THREE.MeshBasicMaterial({ vertexColors: true, transparent: true, opacity: 0.86, side: THREE.DoubleSide, forceSinglePass: true, depthWrite: false });
    mat.onBeforeCompile = (shader) => {
      shader.uniforms.time = this.time;
      shader.uniforms.dayLight = DAY;
      shader.uniforms.rise = this.rise;
      shader.vertexShader = shader.vertexShader
        .replace('#include <common>', '#include <common>\nattribute float run;\nattribute float surf;\nattribute float cap;\nuniform float rise;\nvarying float vRun;')
        .replace('#include <begin_vertex>', '#include <begin_vertex>\nvRun = run;\nif (rise > 0.0) transformed.y = max(transformed.y, min(surf + rise, cap));');
      shader.fragmentShader = shader.fragmentShader
        .replace('#include <common>', '#include <common>\nvarying float vRun;\nuniform float time;\nuniform float dayLight;')
        // Bands of light moving downstream (a tarn, whose `run` is far below zero, is still).
        .replace('#include <color_fragment>', '#include <color_fragment>\ndiffuseColor.rgb *= dayLight;\nif (vRun > -1e5) diffuseColor.rgb *= 0.9 + 0.16 * sin(vRun * 1.3 - time * 3.2) * sin(vRun * 0.37 - time * 1.1);');
    };
    this.mesh = new THREE.Mesh(geo, mat);
    this.mesh.name = 'water';
    this.mesh.frustumCulled = false;
    this.mesh.renderOrder = 1;
  }

  /** (`flood`: the spate now, 0..1, sim/weather.ts.) */
  update(dt: number, flood = 0): void {
    this.time.value += dt;
    this.rise.value = flood * CONFIG.weather.flood.rise;
  }
}

// ---- the lit look (PC) -----------------------------------------------------------------------

const LIT_VERT = /* glsl */ `
  attribute float surf;
  attribute float cap;
  attribute vec2 flow;
  attribute float white;
  uniform float uRise;
  varying vec3 vWorld;
  varying vec3 vColour;
  varying vec2 vFlow;
  varying float vWhite;
  #include <fog_pars_vertex>
  void main() {
    vec3 p = position;
    if (uRise > 0.0) p.y = max(p.y, min(surf + uRise, cap));
    vec4 world = modelMatrix * vec4(p, 1.0);
    vWorld = world.xyz;
    vColour = color;
    vFlow = flow;
    vWhite = white;
    vec4 mvPosition = viewMatrix * world;
    gl_Position = projectionMatrix * mvPosition;
    #include <fog_vertex>
  }`;

const LIT_FRAG = /* glsl */ `
  uniform sampler2D uRip;
  uniform float uRipple;
  uniform float uTime;
  varying vec3 vWorld;
  varying vec3 vColour;
  varying vec2 vFlow;
  varying float vWhite;
  ${WATER_SHADE}
  #include <fog_pars_fragment>
  // The ripples' slope at p (in ripple squares), carried along f (squares a cycle): read at two
  // phases half a cycle apart and blended, so the picture moves with the water without ever
  // being stretched where the flow changes (each phase starts afresh when the other is strong).
  vec2 carried(vec2 p, vec2 f, float cycle, float off) {
    float t = uTime / cycle + off;
    float a = fract(t), b = fract(t + 0.5);
    vec2 s0 = texture2D(uRip, p - f * a).rg - 0.5;
    vec2 s1 = texture2D(uRip, p + 0.37 - f * b).rg - 0.5;
    return mix(s0, s1, abs(1.0 - 2.0 * a));
  }
  void main() {
    vec2 p = vWorld.xz / uRipple;
    float speed = length(vFlow);
    // Two sizes of ripple, the small ones faster and more upset where the water runs fast.
    vec2 s = carried(p, vFlow * 2.0 / uRipple, 2.0, 0.0) + carried(p * 2.3 + 0.21, vFlow * 2.0 * 2.3 / uRipple, 1.3, 0.31) * (0.7 + 0.5 * speed);
    float k = 0.55 + 0.9 * min(1.2, speed) + 1.2 * vWhite;
    vec3 n = normalize(vec3(-s.x * k, 1.0, -s.y * k));
    vec3 V = normalize(cameraPosition - vWorld);
    // White water: lace carried down fast, thick where it falls steepest.
    float t = uTime / 0.8;
    float a = fract(t), b = fract(t + 0.5);
    vec2 fl = vFlow * 0.8 * 0.6;
    vec2 q = vWorld.xz * 0.6;
    float amount = vWhite * (0.55 + 0.4 * vWhite);
    float foam = mix(foamCover(uRip, q - fl * a, amount), foamCover(uRip, q + 0.43 - fl * b, amount), abs(1.0 - 2.0 * a));
    vec3 col = waterShade(vColour, n, V, foam);
    float fres = pow(1.0 - clamp(dot(n, V), 0.0, 1.0), 5.0);
    gl_FragColor = vec4(col, clamp(0.8 + 0.25 * fres + 0.2 * foam, 0.0, 1.0));
    #include <fog_fragment>
  }`;
