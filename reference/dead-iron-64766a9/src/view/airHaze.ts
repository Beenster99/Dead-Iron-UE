import * as THREE from 'three';
import { CONFIG } from '../config';
import { REGION } from '../world/region';
import { AIR } from './airValues';
export { airUniforms } from './airValues';

/**
 * THE AIR (docs/PC_SCENERY_PLAN.md stage PC6; CONFIG.air, the PC tier's). Drawing only.
 *
 * The haze so far was one rule: the further off, the more of the horizon's colour (three.js's
 * fog). This adds, in that same rule, so that everything drawn takes it (PC VR too):
 * - HAZE THAT LIES LOW: a second haze, thick in the valleys and thinning with height (it halves
 *   every `halve` m above the estate's low ground), worked out along each line of sight, so a
 *   valley seen from a top is filled with it, and a top seen from a valley stands clear of it.
 * - MIST: that low haze thickens at dawn (round the sunrise, `dawn`) and with rain and fog in
 *   the weather (`wet`), and thins in the heat of the day (`noon`).
 * - LIGHT IN THE AIR: haze looked at towards the sun is lit by it, warmer and brighter (`glow`,
 *   gathered within `toward` of the sun's way), as real haze is; away from it, it stays grey-blue.
 *
 * How: three.js's four fog chunks are rewritten once, before anything is drawn, to carry the
 * point's place in the world and to work out the low haze and the sun's light. The extra
 * settings live in a few shared uniforms laid into every built-in material's own (the same
 * objects, so they are set once a frame for all). A material that does not have them (some
 * of the game's own shaders) reads them as zero and keeps the old haze.
 */

let laid = false;

/** Rewrites the fog chunks and lays the shared values into every built-in material: once, before anything is drawn. */
export function useAir(): boolean {
  if (laid) return true;
  const A = CONFIG.air;
  if (!A.on || (typeof location !== 'undefined' && new URLSearchParams(location.search).get('air') === 'off')) return false;
  laid = true;
  const C = THREE.ShaderChunk as unknown as Record<string, string>;
  C.fog_pars_vertex = `#ifdef USE_FOG
  varying float vFogDepth;
  varying vec3 vFogWorld;
#endif`;
  // (The point's place in the world from its place in the eye's frame: the view turns and moves, it does not stretch.)
  C.fog_vertex = `#ifdef USE_FOG
  vFogDepth = - mvPosition.z;
  vFogWorld = transpose( mat3( viewMatrix ) ) * ( mvPosition.xyz - viewMatrix[3].xyz );
#endif`;
  C.fog_pars_fragment = `#ifdef USE_FOG
  uniform vec3 fogColor;
  varying float vFogDepth;
  varying vec3 vFogWorld;
  uniform vec4 airSun;
  uniform vec4 airLow;
  uniform vec3 airTint;
  #ifdef FOG_EXP2
    uniform float fogDensity;
  #else
    uniform float fogNear;
    uniform float fogFar;
  #endif
#endif`;
  C.fog_fragment = `#ifdef USE_FOG
  #ifdef FOG_EXP2
    float fogFactor = 1.0 - exp( - fogDensity * fogDensity * vFogDepth * vFogDepth );
  #else
    float fogFactor = smoothstep( fogNear, fogFar, vFogDepth );
  #endif
  vec3 fogHere = fogColor;
  if ( airSun.w > 0.5 ) {
    // The low haze along the line of sight: its thickness falls off with height as exp(-k h),
    // so the amount between the eye and the point is the integral of that along the line.
    vec3 ray = vFogWorld - cameraPosition;
    float dist = max( length( ray ), 1e-3 );
    float k = airLow.y;
    float rise = k * ray.y;
    float along = abs( rise ) > 1e-4 ? ( 1.0 - exp( - rise ) ) / rise : 1.0;
    float amount = airLow.x * exp( - k * ( cameraPosition.y - airLow.z ) ) * along * dist;
    float low = 1.0 - exp( - max( amount, 0.0 ) );
    fogFactor = 1.0 - ( 1.0 - fogFactor ) * ( 1.0 - low );
    // The sun's light in the haze, looked at towards it.
    float toSun = max( dot( ray / dist, airSun.xyz ), 0.0 );
    fogHere = mix( fogColor, airTint, airLow.w * pow( toSun, ${CONFIG.air.toward.toFixed(1)} ) );
  }
  gl_FragColor.rgb = mix( gl_FragColor.rgb, fogHere, fogFactor );
#endif`;
  const L = THREE.ShaderLib as unknown as Record<string, { uniforms: Record<string, THREE.IUniform> }>;
  for (const k of Object.keys(L)) Object.assign(L[k].uniforms, { airSun: { value: AIR.sun }, airLow: { value: AIR.low }, airTint: { value: AIR.tint } });
  // The low haze's base: the estate's low ground (its heights' `base` share up from the lowest).
  const h = Array.from(REGION.heights).sort((a, b) => a - b);
  AIR.low.z = h[Math.floor(h.length * A.base)] ?? 0;
  return true;
}

/**
 * Each frame: the sun's way and colour, and how thick the low haze is now (`hour` the world's
 * clock, `wet` the weather's rain or fog, 0..1, `sun` the light's direction and colour).
 */
export function updateAir(hour: number, wet: number, sunDir: THREE.Vector3, sunColour: THREE.Color, daylight: number): void {
  if (!laid) return;
  const A = CONFIG.air;
  const D = CONFIG.day;
  AIR.sun.x = sunDir.x;
  AIR.sun.y = sunDir.y;
  AIR.sun.z = sunDir.z;
  AIR.sun.w = 1;
  // Mist at dawn: strongest at sunrise, gone `dawn.hours` after; thinner in the heat of the day.
  const sinceDawn = hour - D.sunrise;
  const dawn = Math.max(0, 1 - Math.abs(sinceDawn - A.dawn.peak) / A.dawn.hours);
  const noon = Math.max(0, 1 - Math.abs(hour - (D.sunrise + D.sunset) / 2) / 3);
  const thick = A.density * (1 + A.dawn.extra * dawn * dawn + A.wet * wet) * (1 - A.noon * noon);
  AIR.low.x = thick;
  AIR.low.y = Math.LN2 / A.halve;
  AIR.low.w = A.glow * daylight;
  AIR.tint.x = Math.min(1, 0.55 + 0.6 * sunColour.r);
  AIR.tint.y = Math.min(1, 0.55 + 0.6 * sunColour.g);
  AIR.tint.z = Math.min(1, 0.55 + 0.6 * sunColour.b);
}
