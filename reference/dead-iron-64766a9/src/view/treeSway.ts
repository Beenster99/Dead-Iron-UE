import * as THREE from 'three';
import { CONFIG } from '../config';

/**
 * TREES IN THE WIND (docs/PC_SCENERY_PLAN.md stage PC3; CONFIG.trees.wind). Drawing only: a
 * tree's points are pushed downwind by an amount that grows with their height in the tree
 * (each point's `sway` weight, 0 at the foot, 1 at the crown's top, made with the shape), going
 * and coming in two slow waves, a little out of step from tree to tree so a wood does not move as
 * one. The wind's way is the one the grass's sheen and the snow's ripples already lie by
 * (CONFIG.terrain.surfaceDetail.wind.from); the weather has no wind of its own.
 *
 * The same few lines go into the tree's own material, its shadow's and its ink line's, so the
 * three move together. A shape with no `sway` weight does not move (its value is 0: see
 * `defaultAttributeValues` on the ink).
 */
export const SWAY = {
  swayTime: { value: 0 },
  swayAmp: { value: CONFIG.trees.wind.amp },
  swayDir: {
    value: new THREE.Vector2(
      Math.sin(((CONFIG.terrain.surfaceDetail.wind.from + 180) * Math.PI) / 180),
      -Math.cos(((CONFIG.terrain.surfaceDetail.wind.from + 180) * Math.PI) / 180),
    ),
  },
};

/** Uniform and attribute declarations, then the function: how far (in the shape's own frame) a point of weight `w` moves now. */
export const SWAY_PARS = /* glsl */ `
attribute float sway;
uniform float swayTime;
uniform float swayAmp;
uniform vec2 swayDir;
vec3 treeSway( float w, mat4 inst ) {
  if ( w <= 0.0 ) return vec3( 0.0 );
  vec2 at = vec2( inst[3][0], inst[3][2] );
  float ph = swayTime * ${CONFIG.trees.wind.speed.toFixed(3)} + dot( at, vec2( 0.031, 0.047 ) );
  float s = w * w * swayAmp * ( 0.65 + 0.35 * sin( ph ) + 0.25 * sin( ph * 2.3 + 1.7 ) );
  // (The wind's way in the copy's own frame: each tree is turned its own way.)
  vec3 d = transpose( mat3( inst ) ) * vec3( swayDir.x, 0.0, swayDir.y );
  return normalize( vec3( d.x, 0.0, d.z ) + 1e-5 ) * s;
}
`;

/** Puts the sway into a built-in material's vertex shader (the tree's own, or its shadow's). */
export function withSway(m: THREE.Material): THREE.Material {
  m.onBeforeCompile = (shader) => {
    Object.assign(shader.uniforms, SWAY);
    shader.vertexShader = shader.vertexShader
      .replace('#include <common>', `#include <common>\n${SWAY_PARS}`)
      .replace('#include <begin_vertex>', '#include <begin_vertex>\n#ifdef USE_INSTANCING\ntransformed += treeSway( sway, instanceMatrix );\n#endif');
  };
  m.customProgramCacheKey = () => 'treeSway';
  return m;
}
