import * as THREE from 'three';
import { CONFIG } from '../config';
import { clamp } from '../core/math';
import type { DigMap } from '../sim/dig';
import { softnessAt } from '../sim/terrain';

/**
 * Ruts: a small picture of how pressed the ground is round where you are. The ground's shader
 * (view/terrainView.ts) reads it to darken the wheel tracks and shade their edges so they
 * look pressed in. The ground's mesh is never changed.
 *
 * The picture is a copy of the DIG MAP (sim/dig.ts: what the ground remembers of the wheels),
 * point for point: `size` x `size` points covering `span` m square, on the map's own grid. It
 * never has to be shifted as you move: a point on the ground always uses the same
 * texel (its position, wrapped round the picture's edge); the texels that fall out of the
 * window behind her are filled again from the map as they come round in front. So ruts are
 * still there when you come back to them, and every truck's show.
 */
const C = CONFIG.ruts;

/**
 * The least shade any mark has, however firm the ground (CONFIG.ruts): a flattened track
 * through grass is `mark` dark once `markDepth` deep, and torn turf darker again, by half what
 * is left, from `torn[0]` to `torn[1]` deep (the ground's shader shows bare earth over that).
 */
export function markShade(depth: number): number {
  const R = CONFIG.ruts;
  const torn = clamp((depth - R.torn[0]) / (R.torn[1] - R.torn[0]), 0, 1);
  return R.mark * Math.min(1, depth / R.markDepth) + (1 - R.mark) * 0.5 * torn;
}

export class RutMap {
  readonly texture: THREE.DataTexture;
  /** The window's middle (world x, z): the shader fades the picture out toward its edge. */
  readonly centre = new THREE.Vector2();
  readonly texel = C.span / C.size;
  private readonly data = new Uint8Array(C.size * C.size);
  /** The window's corner, in texels (world position / texel, rounded down). */
  private originX = 0;
  private originZ = 0;
  private started = false;

  constructor() {
    this.texture = new THREE.DataTexture(this.data, C.size, C.size, THREE.RedFormat, THREE.UnsignedByteType);
    this.texture.wrapS = this.texture.wrapT = THREE.RepeatWrapping;
    this.texture.magFilter = THREE.LinearFilter;
    this.texture.minFilter = THREE.LinearFilter;
    this.texture.needsUpdate = true;
  }

  private static wrap(i: number): number {
    return ((i % C.size) + C.size) % C.size;
  }

  /**
   * How dark a point of the picture is for a depth in the map (`units`): mostly how deep,
   * and partly how soft the ground is there (wet ground shows a wheel's passing more).
   */
  private shade(i: number, j: number, units: number): number {
    if (!units) return 0;
    const depth = units * CONFIG.dig.unit;
    const soft = softnessAt((i + 0.5) * this.texel, (j + 0.5) * this.texel);
    const wet = clamp((soft - C.from) / (1 - C.from), 0, 1) * Math.min(1, depth / 0.03);
    return Math.round(255 * clamp(Math.max(markShade(depth), wet * 0.55 + (depth / CONFIG.truck.mud.maxSink) * 0.45), 0, 1));
  }

  /** Copies the map into the picture over the grid points i0..i1, j0..j1 (within the window). */
  private copy(dig: DigMap, i0: number, i1: number, j0: number, j1: number): void {
    const n = C.size;
    i0 = Math.max(i0, this.originX);
    i1 = Math.min(i1, this.originX + n - 1);
    j0 = Math.max(j0, this.originZ);
    j1 = Math.min(j1, this.originZ + n - 1);
    for (let j = j0; j <= j1; j++) {
      const row = RutMap.wrap(j) * n;
      for (let i = i0; i <= i1; i++) this.data[row + RutMap.wrap(i)] = this.shade(i, j, dig.at(i, j));
    }
    if (i1 >= i0 && j1 >= j0) this.texture.needsUpdate = true;
  }

  /** Keeps the window round (x, z), and the picture a copy of the map inside it. Call each frame. (It reads the map's `touched` list and `wiped` flag; whoever calls clears them after everything has read them.) */
  follow(x: number, z: number, dig: DigMap): void {
    const n = C.size;
    const ox = Math.floor(x / this.texel) - n / 2;
    const oz = Math.floor(z / this.texel) - n / 2;
    const dx = this.started ? ox - this.originX : n;
    const dz = this.started ? oz - this.originZ : n;
    const was = [this.originX, this.originZ];
    this.started = true;
    this.originX = ox;
    this.originZ = oz;
    if (dig.wiped || Math.abs(dx) >= n || Math.abs(dz) >= n) {
      // A new game, or a jump to somewhere else: the whole window again.
      this.copy(dig, ox, ox + n - 1, oz, oz + n - 1);
    } else {
      // The columns and rows that have just come into the window.
      if (dx > 0) this.copy(dig, was[0] + n, ox + n - 1, oz, oz + n - 1);
      if (dx < 0) this.copy(dig, ox, was[0] - 1, oz, oz + n - 1);
      if (dz > 0) this.copy(dig, ox, ox + n - 1, was[1] + n, oz + n - 1);
      if (dz < 0) this.copy(dig, ox, ox + n - 1, oz, was[1] - 1);
      // And wherever a wheel has pressed since last frame.
      const r = Math.ceil(CONFIG.dig.tread / this.texel) + 2;
      for (let k = 0; k < dig.touched.length; k += 2) {
        const i = Math.floor(dig.touched[k] / this.texel);
        const j = Math.floor(dig.touched[k + 1] / this.texel);
        this.copy(dig, i - r, i + r, j - r, j + r);
      }
    }
    this.centre.set(x, z);
  }
}
