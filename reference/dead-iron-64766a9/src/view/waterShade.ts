import * as THREE from 'three';
import { CONFIG } from '../config';
import { DAY, LIGHT } from './skyView';
import { CEL } from './celStyle';
import { len2 } from '../core/math';

/**
 * How the PC's water is lit (the high tier: CONFIG.waterLook `lit`, CONFIG.splash `spray`):
 * the one rule shared by the burns' and tarns' surface (view/waterView.ts) and the bow wave a
 * truck pushes (view/waterSpray.ts), so where the wave runs out into the burn the two match.
 *
 * What is modelled, as a picture only:
 *   - the water's own colour lit as the solid world is (the sun on its slope, the sky's glow);
 *   - the sky reflected, much more at a glancing look than straight down (Fresnel: about 2 %
 *     looking straight in, nearly all of it along the surface), the haze's colour low and the
 *     sky's overhead colour higher, by which way the reflected ray goes;
 *   - the sun's glint off each ripple (a sharp highlight on the surface's slope);
 *   - foam, white, lit by the sun and the sky and not glinting.
 * Small ripples come from a made picture of slopes (`rippleTexture`), read twice at two sizes.
 */

/** The uniforms the rule reads (shared: set once, by SkyView's LIGHT and DAY). */
export function waterUniforms(): Record<string, THREE.IUniform> {
  const W = CONFIG.waterLook;
  return {
    ...THREE.UniformsUtils.clone(THREE.UniformsLib.fog),
    uDay: DAY,
    uSunDir: LIGHT.dir,
    uSun: LIGHT.sun,
    uSky: LIGHT.sky,
    uGround: LIGHT.ground,
    uHorizon: LIGHT.horizon,
    uZenith: LIGHT.zenith,
    uReflect: { value: W.reflect },
    uGlint: { value: W.glint },
    uShine: { value: W.shine },
    uBands: { value: CEL ? CONFIG.cel.bands + 1 : 0 },
  };
}

/**
 * GLSL: `waterShade(base, n, V, foam)`: the colour of water of colour `base` with world normal
 * `n`, looked at from along `V` (unit, toward the eye), with `foam` (0..1) of it white.
 */
export const WATER_SHADE = /* glsl */ `
  uniform float uDay;
  uniform vec3 uSunDir;
  uniform vec3 uSun;
  uniform vec3 uSky;
  uniform vec3 uGround;
  uniform vec3 uHorizon;
  uniform vec3 uZenith;
  uniform float uReflect;
  uniform float uGlint;
  uniform float uShine;
  uniform float uBands;
  vec3 waterShade(vec3 base, vec3 n, vec3 V, float foam) {
    float ndl = max(dot(n, uSunDir), 0.0);
    if (uBands > 0.0) ndl = floor(ndl * uBands + 0.5) / uBands;
    vec3 ambient = mix(uGround, uSky, 0.5 + 0.5 * n.y);
    vec3 body = base * (uSun * ndl + ambient);
    float ndv = clamp(dot(n, V), 0.0, 1.0);
    float fres = uReflect * (0.02 + 0.98 * pow(1.0 - ndv, 5.0));
    vec3 R = reflect(-V, n);
    // (The reflected sky: its haze low, its own colour higher; never from below the horizon.)
    vec3 sky = mix(uHorizon, uZenith, smoothstep(0.0, 0.55, R.y)) * mix(1.0, uDay, 0.5);
    vec3 col = mix(body, sky, fres);
    // The sun's glint: sharp, off the ripples' slopes.
    float g = pow(max(dot(R, uSunDir), 0.0), uShine) * uGlint;
    if (uBands > 0.0) g = step(0.35, g) * uGlint;
    col += uSun * g * (1.0 - foam) * 3.0;
    vec3 white = vec3(0.92, 0.95, 0.97) * (uSun * (0.35 + 0.65 * ndl) + ambient * 1.25);
    return mix(col, white, foam);
  }
  // How much of the water at p (in the foam picture's squares) is white, for \`amount\` of foam
  // (0 none .. 1 solid): the bubbles' walls on clumps, so a little foam is lace in patches and
  // streaks and a lot is a white mass.
  float foamCover(sampler2D t, vec2 p, float amount) {
    float lace = texture2D(t, p).b;
    float clump = texture2D(t, p * 0.29 + 0.17).a;
    float n = lace * 0.5 + clump * 0.7;
    // (No foam at all for none: the picture's highest is 1.2.)
    float th = 1.25 - amount * 1.5;
    return smoothstep(th, th + 0.25, n);
  }
`;

/**
 * The ripples' picture, made once: a wrapping square of small waves' slopes (rg: the slope
 * across and along, 0.5 level), from a few octaves of wrapping value noise. `b`: a wrapping
 * lace of foam (the walls between bubbles of many sizes, from cellular noise at two scales);
 * `a`: clumps (a soft wrapping noise), which break foam up into patches and streaks.
 */
export function rippleTexture(size = 256): THREE.DataTexture {
  let r = 9871;
  const rnd = () => ((r = (r * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
  const smooth = (t: number) => t * t * (3 - 2 * t);
  const octave = (g: number) => {
    const lat = Array.from({ length: g * g }, rnd);
    return (x: number, y: number) => {
      const fx = x * g, fy = y * g;
      const x0 = Math.floor(fx), y0 = Math.floor(fy);
      const tx = smooth(fx - x0), ty = smooth(fy - y0);
      const at = (i: number, j: number) => lat[(((j % g) + g) % g) * g + (((i % g) + g) % g)];
      const a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx;
      const b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx;
      return a + (b - a) * ty;
    };
  };
  const oct = [4, 8, 16].map(octave);
  const h = new Float32Array(size * size);
  for (let j = 0; j < size; j++)
    for (let i = 0; i < size; i++) {
      let v = 0, w = 1;
      for (const o of oct) {
        v += o(i / size, j / size) * w;
        w *= 0.5;
      }
      h[j * size + i] = v;
    }
  // Cellular noise for the lace: the distance to the nearest of a few points a cell, less the next nearest.
  const scales = [12, 27].map((cells) => ({ cells, pts: Array.from({ length: cells * cells }, () => [rnd(), rnd()]) }));
  const clumpOct = [3, 6, 12, 24].map(octave);
  const data = new Uint8Array(size * size * 4);
  for (let j = 0; j < size; j++)
    for (let i = 0; i < size; i++) {
      const at = (x: number, y: number) => h[(((y % size) + size) % size) * size + (((x % size) + size) % size)];
      const sx = (at(i + 1, j) - at(i - 1, j)) * size * 0.03;
      const sy = (at(i, j + 1) - at(i, j - 1)) * size * 0.03;
      // (Bubbles of two sizes: the walls of the bigger and of the smaller, the stronger of the two.)
      let lace = 0;
      for (const { cells, pts } of scales) {
        const u = (i / size) * cells, v = (j / size) * cells;
        const cu = Math.floor(u), cv = Math.floor(v);
        let f1 = 9, f2 = 9;
        for (let dj = -1; dj <= 1; dj++)
          for (let di = -1; di <= 1; di++) {
            const ci = cu + di, cj = cv + dj;
            const p = pts[(((cj % cells) + cells) % cells) * cells + (((ci % cells) + cells) % cells)];
            const d = len2(ci + p[0] - u, cj + p[1] - v);
            if (d < f1) [f1, f2] = [d, f1];
            else if (d < f2) f2 = d;
          }
        lace = Math.max(lace, (1 - Math.min(1, (f2 - f1) * 2.4)) * (cells > 20 ? 0.85 : 1));
      }
      let clump = 0, cw = 1, ct = 0;
      for (const o of clumpOct) {
        clump += o(i / size, j / size) * cw;
        ct += cw;
        cw *= 0.55;
      }
      clump = Math.max(0, Math.min(1, (clump / ct - 0.5) * 2.2 + 0.5));
      const k = (j * size + i) * 4;
      data[k] = Math.round(Math.max(0, Math.min(1, 0.5 + sx)) * 255);
      data[k + 1] = Math.round(Math.max(0, Math.min(1, 0.5 + sy)) * 255);
      data[k + 2] = Math.round(lace * 255);
      data[k + 3] = Math.round(clump * 255);
    }
  const tex = new THREE.DataTexture(data, size, size, THREE.RGBAFormat);
  tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
  tex.magFilter = THREE.LinearFilter;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.generateMipmaps = true;
  tex.needsUpdate = true;
  return tex;
}

let shared: THREE.DataTexture | null = null;
/** The one ripple picture, made when first wanted. */
export function ripples(): THREE.DataTexture {
  return (shared ??= rippleTexture());
}
