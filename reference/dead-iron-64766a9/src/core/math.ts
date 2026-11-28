/**
 * Plain-data math types used in simulation state. Simulation code may use Three.js
 * math classes (Vector3, Quaternion) internally as scratch values, but anything
 * stored in WorldState uses these tuples so it stays JSON-serializable.
 */
export type Vec3 = [number, number, number];
/** Quaternion as [x, y, z, w]. */
export type Quat = [number, number, number, number];
export type RGB = [number, number, number];

export const clamp = (v: number, lo: number, hi: number): number => Math.min(hi, Math.max(lo, v));
export const lerp = (a: number, b: number, t: number): number => a + (b - a) * t;
export const DEG = Math.PI / 180;
/**
 * Lengths of a 2D and a 3D vector. Use these, not `Math.hypot`, in anything run each frame or
 * tick: the browser's `Math.hypot` makes throwaway memory on every call (and is several times
 * slower), and the clean-up of that memory stalls frames (the turning judder, change set 254).
 */
export const len2 = (x: number, y: number): number => Math.sqrt(x * x + y * y);
export const len3 = (x: number, y: number, z: number): number => Math.sqrt(x * x + y * y + z * z);

/** Wrap to [0, m). */
export const wrap = (v: number, m: number): number => ((v % m) + m) % m;

export function lerpRGB(a: RGB, b: RGB, t: number): RGB {
  return [lerp(a[0], b[0], t), lerp(a[1], b[1], t), lerp(a[2], b[2], t)];
}

/** 0xRRGGBB -> linear-ish [0..1] sRGB triplet (no colour-space conversion). */
export function hexToRGB(hex: number): RGB {
  return [((hex >> 16) & 255) / 255, ((hex >> 8) & 255) / 255, (hex & 255) / 255];
}
