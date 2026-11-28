import type * as THREE from 'three';

/**
 * The air's shared values (view/airHaze.ts), in a file of their own with nothing imported, so
 * the cel look's ink (view/celStyle.ts) can take them without loading the estate.
 */

/** The shared values (plain objects, not three.js vectors, so every material's copy is the same object). */
export const AIR = {
  /** x, y, z: the way to the sun (world, unit); w: 1 when the low haze is on. */
  sun: { x: 0, y: 1, z: 0, w: 0 },
  /** x: the low haze's thickness at its base (per m); y: how fast it thins with height (per m); z: its base height (m); w: the sun's glow in it. */
  low: { x: 0, y: 0, z: 0, w: 0 },
  /** The sun's light colour in the haze. */
  tint: { x: 1, y: 1, z: 1 },
};

/**
 * The air's uniforms for a material of the game's own (a ShaderMaterial, which does not get the
 * built-in materials' set): with these and three.js's fog chunks included, it takes the same
 * haze as everything else (the cel look's ink lines, view/celStyle.ts). On the light tier
 * they stay at zero, and it takes the old haze.
 */
export function airUniforms(): Record<string, THREE.IUniform> {
  return { airSun: { value: AIR.sun }, airLow: { value: AIR.low }, airTint: { value: AIR.tint } };
}

